import * as assert from "node:assert/strict";
import * as fs from "node:fs";
import * as path from "node:path";
import * as vscode from "vscode";
import { storeCompilerSuggestions } from "../../utils/compilerDiagnostics";

const EXTENSION_ID = "VitteStudio.vitte-studio";

interface ExtensionTestApi {
  apiVersion: "1.0.0";
  extensionVersion: string;
  capabilities: {
    status: true;
    restart: true;
    runAction: true;
    serverResolutionTestHook: true;
    shutdownTestHook: true;
  };
  getStatusText(): string;
  getStatusTooltip(): string;
  getClientState(): unknown;
  runAction(action: string): Promise<void>;
  shutdownForTest(): Promise<void>;
  resolveRuntimeForTest(uri: string): Promise<{ found: boolean; cliPath?: string }>;
  resolveServerModuleForTest(ctx: Pick<vscode.ExtensionContext, "asAbsolutePath">): string;
}

async function waitUntil(condition: () => boolean | Promise<boolean>, timeout = 5000, step = 50): Promise<void> {
  const start = Date.now();
  while (Date.now() - start <= timeout) {
    if (await condition()) {
      return;
    }
    await new Promise((resolve) => setTimeout(resolve, step));
  }
  throw new Error("Timed out waiting for condition");
}

async function getRegisteredCommands(): Promise<Set<string>> {
  return new Set(await vscode.commands.getCommands(true));
}

suite("Vitte extension", () => {
  let extension: vscode.Extension<unknown> | undefined;
  let api: ExtensionTestApi | undefined;

  suiteSetup(async () => {
    extension = vscode.extensions.getExtension(EXTENSION_ID);
    assert.ok(extension, "Extension introuvable dans le registre VS Code");
    await extension.activate();
    assert.ok(extension.isActive, "Extension non active après activation");
    api = extension.exports as ExtensionTestApi;
  });

  test("Extension s’active sans erreur", () => {
    assert.ok(extension, "Extension non initialisée");
    assert.ok(extension.isActive, "Extension non active après activation");
    assert.ok(api, "API de test non exposée par l’extension");
  });

  test("API publique versionnée: contrat stable exposé", () => {
    const testApi = api;
    assert.ok(testApi, "API de test non disponible");
    assert.equal(testApi.apiVersion, "1.0.0", "Version de contrat API inattendue");
    assert.equal(typeof testApi.extensionVersion, "string");
    assert.ok(testApi.extensionVersion.length > 0, "La version de l’extension doit être exposée");
    assert.equal(testApi.capabilities.status, true);
    assert.equal(testApi.capabilities.restart, true);
    assert.equal(testApi.capabilities.runAction, true);
    assert.equal(testApi.capabilities.serverResolutionTestHook, true);
    assert.equal(testApi.capabilities.shutdownTestHook, true);
  });

  test("Les commandes principales sont déclarées", async () => {
    const commands = await getRegisteredCommands();
    const expected = [
      "vitte.showServerLog",
      "vitte.restartServer",
      "vitte.runAction",
      "vitte.quickActions",
      "vitte.diagnostics.refreshHelpCache",
      "vitte.diagnostics.exportSnapshot",
      "vitte.diagnostics.exportExplainBundle",
      "vitte.diagnostics.openDoc",
      "vitte.diagnostics.goToFirstErrorInFile",
      "vitte.topSyntaxErrors.setCodeFilter",
      "vitte.topSyntaxErrors.clearCodeFilter",
      "vitte.codelens.openRefs",
    ];

    for (const cmd of expected) {
      assert.ok(commands.has(cmd), `Commande ${cmd} non enregistrée`);
    }
  });

  test("Toutes les commandes contribuées sont enregistrées après activation", async () => {
    const ext = extension;
    assert.ok(ext, "Extension non initialisée");
    const packageJson = JSON.parse(
      fs.readFileSync(path.join(ext.extensionPath, "package.json"), "utf8"),
    ) as { contributes?: { commands?: { command?: unknown }[] } };
    const declared = (packageJson.contributes?.commands ?? [])
      .map((entry) => entry.command)
      .filter((command): command is string => typeof command === "string")
      .filter((command) => command.startsWith("vitte."));
    const registered = await getRegisteredCommands();
    const missing = declared.filter((command) => !registered.has(command));

    assert.deepEqual(missing, [], `Commandes déclarées mais non enregistrées: ${missing.join(", ")}`);
  });

  test("Smoke E2E: commandes critiques exécutables sans crash", async () => {
    const critical = [
      "vitte.moduleGraph.refresh",
      "vitte.commandCenter.refresh",
      "vitte.packageProblems.refresh",
      "vitte.offline.refresh",
      "vitte.offline.copyReport",
      "vitte.diagnostics.refresh",
      "vitte.topSyntaxErrors.refresh",
    ];

    const available = await getRegisteredCommands();
    const runnable = critical.filter((cmd) => available.has(cmd));
    await vscode.commands.executeCommand("workbench.action.closeAllEditors");
    for (const cmd of runnable) {
      await assert.doesNotReject(
        async () => withTimeout(vscode.commands.executeCommand(cmd), 4000, cmd),
        `La commande ${cmd} ne doit pas faire planter l'extension`,
      );
    }
  });

  test("La commande restart redémarre le client", async () => {
    const testApi = api;
    assert.ok(testApi, "API de test non disponible");
    await vscode.commands.executeCommand("vitte.restartServer");
    await waitUntil(() => testApi.getStatusText().startsWith("$(check)"), 8000);
    const tooltip = testApi.getStatusTooltip().toLowerCase();
    assert.ok(
      tooltip.includes("opérationnel") || tooltip.includes("running") || tooltip.includes("ready") || tooltip.includes("prêt"),
      "Le statut du client n’indique pas qu’il est démarré"
    );
    assert.ok(
      tooltip.includes("diagnostics"),
      "Le statut ne mentionne pas la synthèse des diagnostics"
    );
  });

  test("LSP E2E: completion, symboles, définition, références et renommage", async function () {
    this.timeout(45000);
    const workspace = vscode.workspace.workspaceFolders?.[0];
    assert.ok(workspace, "Le test d’intégration exige un workspace VS Code");

    const filePath = path.join(
      workspace.uri.fsPath,
      `vitte-lsp-capabilities-${Date.now().toString(36)}.vit`,
    );
    const source = [
      "space editor_test",
      "",
      "proc nested(left: int, right: int) -> int {",
      "    give left + right;",
      "}",
      "",
      "proc vitteEditorTarget(value: int, label: string) -> int {",
      "    give value;",
      "}",
      "",
      "proc main() -> int {",
      "    let result = vitteEditorTarget(nested(1, 2), \"ok\");",
      "    give result;",
      "}",
      "pro",
    ].join("\n");

    fs.writeFileSync(filePath, source, "utf8");
    try {
      const document = await vscode.workspace.openTextDocument(vscode.Uri.file(filePath));
      await vscode.window.showTextDocument(document, { preview: false });

      const completion = await withTimeout(
        vscode.commands.executeCommand<vscode.CompletionList>(
          "vscode.executeCompletionItemProvider",
          document.uri,
          new vscode.Position(14, 3),
        ),
        8000,
        "Vitte completion",
      );
      assert.ok(
        completion?.items.some((item) => item.label === "proc"),
        "La complétion du mot-clé proc doit être disponible",
      );

      const callLine = source.split("\n")[11] ?? "";
      let signatureHelp: vscode.SignatureHelp | undefined;
      await waitUntil(async () => {
        signatureHelp = await withTimeout(
          vscode.commands.executeCommand<vscode.SignatureHelp>(
            "vscode.executeSignatureHelpProvider",
            document.uri,
            new vscode.Position(
              11,
              callLine.indexOf("vitteEditorTarget(") + "vitteEditorTarget(nested(1, 2), ".length,
            ),
          ),
          8000,
          "Vitte signature help",
        );
        return signatureHelp?.activeParameter === 1;
      }, 8000, 100);
      assert.equal(signatureHelp?.activeParameter, 1, JSON.stringify(signatureHelp));
      assert.match(
        signatureHelp?.signatures[0]?.label ?? "",
        /vitteEditorTarget\(value: int, label: string\) -> int/,
      );

      let nestedSignatureHelp: vscode.SignatureHelp | undefined;
      await waitUntil(async () => {
        nestedSignatureHelp = await withTimeout(
          vscode.commands.executeCommand<vscode.SignatureHelp>(
            "vscode.executeSignatureHelpProvider",
            document.uri,
            new vscode.Position(11, callLine.indexOf("nested(") + "nested(1, ".length),
          ),
          8000,
          "Vitte nested-call signature help",
        );
        return nestedSignatureHelp?.activeParameter === 1;
      }, 8000, 100);
      assert.equal(nestedSignatureHelp?.activeParameter, 1);
      assert.match(nestedSignatureHelp?.signatures[0]?.label ?? "", /nested\(left: int, right: int\) -> int/);

      const symbols = await withTimeout(
        vscode.commands.executeCommand<vscode.DocumentSymbol[]>(
          "vscode.executeDocumentSymbolProvider",
          document.uri,
        ),
        8000,
        "Vitte document symbols",
      );
      const flattenSymbols = (items: readonly vscode.DocumentSymbol[]): vscode.DocumentSymbol[] =>
        items.flatMap((symbol) => [symbol, ...flattenSymbols(symbol.children)]);
      const allSymbols = flattenSymbols(symbols ?? []);
      assert.ok(allSymbols.some((symbol) => symbol.name === "vitteEditorTarget"));
      assert.ok(allSymbols.some((symbol) => symbol.name === "main"));

      const callPosition = new vscode.Position(11, callLine.indexOf("vitteEditorTarget"));
      const definitions = await withTimeout(
        vscode.commands.executeCommand<vscode.Location[]>(
          "vscode.executeDefinitionProvider",
          document.uri,
          callPosition,
        ),
        8000,
        "Vitte go to definition",
      );
      assert.ok(definitions?.some((location) => location.range.start.line === 6));

      let references: vscode.Location[] | undefined;
      await waitUntil(async () => {
        references = await withTimeout(
          vscode.commands.executeCommand<vscode.Location[]>(
            "vscode.executeReferenceProvider",
            document.uri,
            callPosition,
            { includeDeclaration: true },
          ),
          8000,
          "Vitte find references",
        );
        return (references?.length ?? 0) >= 2;
      }, 8000, 100);
      assert.ok(
        (references?.length ?? 0) >= 2,
        `La déclaration et l’appel doivent être référencés; reçu ${JSON.stringify(references ?? [])}`,
      );

      const codeLenses = await withTimeout(
        vscode.commands.executeCommand<vscode.CodeLens[]>("vscode.executeCodeLensProvider", document.uri),
        8000,
        "Vitte reference code lenses",
      );
      const referenceLens = codeLenses?.find((lens) => lens.command?.command === "vitte.codelens.openRefs");
      assert.ok(referenceLens?.command, "Les déclarations sources exposent une lens de références");
      const lensArguments: unknown[] = referenceLens.command.arguments ?? [];
      const lensUri = lensArguments[0];
      const positionValue = lensArguments[1];
      if (typeof lensUri !== "string" || !positionValue || typeof positionValue !== "object"
        || !("line" in positionValue) || !("character" in positionValue)
        || typeof positionValue.line !== "number" || typeof positionValue.character !== "number") {
        throw new Error("La lens doit transmettre une URI et une position LSP valides");
      }
      await withTimeout(
        vscode.commands.executeCommand(referenceLens.command.command, lensUri, new vscode.Position(positionValue.line, positionValue.character)),
        8000,
        "Vitte reference code lens command",
      );

      const rename = await withTimeout(
        vscode.commands.executeCommand<vscode.WorkspaceEdit>(
          "vscode.executeDocumentRenameProvider",
          document.uri,
          callPosition,
          "vitteEditorRenamed",
        ),
        8000,
        "Vitte rename",
      );
      assert.ok(
        (rename?.get(document.uri).length ?? 0) >= 2,
        "Le renommage doit modifier la déclaration et l’appel",
      );
    } finally {
      try {
        await withTimeout(
          vscode.commands.executeCommand("workbench.action.closeActiveEditor"),
          3000,
          "close LSP test editor",
        );
      } finally {
        fs.unlinkSync(filePath);
      }
    }
  });

  test("La commande runAction explique que le formatage est indisponible sans appeler un formateur", async () => {
    const testApi = api;
    assert.ok(testApi, "API de test non disponible");

    const disposables: vscode.Disposable[] = [];
    let formatCalled = false;
    let unavailableMessage = "";

    disposables.push(
      vscode.commands.registerCommand("editor.action.formatDocument", () => {
        formatCalled = true;
      })
    );

    const windowAny = vscode.window as unknown as { showQuickPick: (...args: unknown[]) => Thenable<unknown> };
    const originalQuickPick = windowAny.showQuickPick;
    windowAny.showQuickPick = () => Promise.resolve({
      label: "Format document (unavailable)",
      description: "No canonical compatible Vitte formatter is installed.",
      action: "format",
    });
    const warningAny = vscode.window as unknown as { showWarningMessage: (...args: unknown[]) => Thenable<unknown> };
    const originalWarning = warningAny.showWarningMessage;
    warningAny.showWarningMessage = (...args: unknown[]) => {
      unavailableMessage = typeof args[0] === "string" ? args[0] : "";
      return Promise.resolve(undefined);
    };

    const document = await vscode.workspace.openTextDocument({ content: "test", language: "vitte" });
    await vscode.window.showTextDocument(document, { preview: false });

    try {
      await vscode.commands.executeCommand("vitte.runAction");
      await waitUntil(() => unavailableMessage.length > 0, 1000, 20);
    } finally {
      windowAny.showQuickPick = originalQuickPick;
      warningAny.showWarningMessage = originalWarning;
      for (const disposable of disposables) {
        disposable.dispose();
      }
      await vscode.commands.executeCommand("workbench.action.closeActiveEditor");
    }

    assert.equal(formatCalled, false, "Aucun fallback VS Code formatter ne doit être lancé");
    assert.match(unavailableMessage, /no canonical compatible formatter/i);
  });

  test("Une résolution sans serveur signale une erreur explicite", () => {
    const ext = extension;
    assert.ok(ext, "Extension non initialisée");
    const testApi = api;
    assert.ok(testApi, "API de test non disponible");

    const fakeRoot = path.join(
      ext.extensionPath,
      ".test-missing-server",
      Date.now().toString(36)
    );
    assert.ok(!fs.existsSync(fakeRoot), "Le répertoire factice ne devrait pas exister");
    const fakeContext = {
      asAbsolutePath: (relPath: string) => path.join(fakeRoot, relPath),
    } as Pick<vscode.ExtensionContext, "asAbsolutePath">;

    assert.throws(
      () => testApi.resolveServerModuleForTest(fakeContext),
      /(?:Module serveur Vitte introuvable|Packaged Vitte language server is missing)/
    );
  });

  test("Quick Actions exécutent la séquence d’onboarding", async () => {
    const runOrder: string[] = [];
    const tracked = new Set(["vitte.detectToolchain", "vitte.build"]);
    const commandsAny = vscode.commands as unknown as {
      executeCommand: (command: string, ...rest: unknown[]) => Thenable<unknown>;
    };
    const originalExecuteCommand = commandsAny.executeCommand.bind(vscode.commands);

    commandsAny.executeCommand = (command: string, ...rest: unknown[]) => {
      if (tracked.has(command)) {
        runOrder.push(command);
        return Promise.resolve(undefined);
      }
      return originalExecuteCommand(command, ...rest);
    };

    const windowAny = vscode.window as unknown as {
      createQuickPick: (options?: vscode.QuickPickOptions) => vscode.QuickPick<vscode.QuickPickItem>;
    };
    const originalCreateQuickPick = windowAny.createQuickPick;
    let createdQuickPick: QuickPickStub<vscode.QuickPickItem> | undefined;

    windowAny.createQuickPick = () => {
      createdQuickPick = new QuickPickStub<vscode.QuickPickItem>();
      return createdQuickPick;
    };

    try {
      const commandPromise = vscode.commands.executeCommand("vitte.quickActions");
      const quickPick = await waitFor(() => createdQuickPick, 1000);
      const items = await quickPick.waitForItems(
        (list) => list.some((item) => (item as QuickActionItemMetadata).actionId === "onboarding.setup"),
      );
      const target = items.find((item) => (item as QuickActionItemMetadata).actionId === "onboarding.setup");
      assert.ok(target, "Action onboarding.setup introuvable");
      quickPick.selectedItems = [target];
      quickPick.fireAccept();
      await commandPromise;

      assert.deepEqual(
        runOrder,
        ["vitte.detectToolchain", "vitte.build"],
        "La séquence Run setup n’a pas déclenché tous les sous-commandes"
      );
    } finally {
      windowAny.createQuickPick = originalCreateQuickPick;
      commandsAny.executeCommand = originalExecuteCommand;
    }
  });

  test("Quick Actions respectent les séquences configurées", async () => {
    const cfg = vscode.workspace.getConfiguration("vitte");
    const customSequence = [
      {
        id: "custom.buildTestBench",
        label: "Build + Test + Bench",
        steps: [
          { command: "vitte.build" },
          { command: "vitte.test" },
          { command: "vitte.bench" }
        ]
      }
    ];
    await cfg.update("quickActions.sequences", customSequence, vscode.ConfigurationTarget.Global);

    const runOrder: string[] = [];
    const tracked = new Set<string>(["vitte.build", "vitte.test", "vitte.bench"]);
    const commandsAny = vscode.commands as unknown as {
      executeCommand: (command: string, ...rest: unknown[]) => Thenable<unknown>;
    };
    const originalExecuteCommand = commandsAny.executeCommand.bind(vscode.commands);
    commandsAny.executeCommand = (command: string, ...rest: unknown[]) => {
      if (tracked.has(command)) {
        runOrder.push(command);
        return Promise.resolve(undefined);
      }
      return originalExecuteCommand(command, ...rest);
    };

    const windowAny = vscode.window as unknown as {
      createQuickPick: (options?: vscode.QuickPickOptions) => vscode.QuickPick<vscode.QuickPickItem>;
    };
    const originalCreateQuickPick = windowAny.createQuickPick;
    let createdQuickPick: QuickPickStub<vscode.QuickPickItem> | undefined;
    windowAny.createQuickPick = () => {
      createdQuickPick = new QuickPickStub<vscode.QuickPickItem>();
      return createdQuickPick;
    };

    try {
      const commandPromise = vscode.commands.executeCommand("vitte.quickActions");
      const quickPick = await waitFor(() => createdQuickPick, 1000);
      const items = await quickPick.waitForItems(
        (list) => list.some((item) => (item as QuickActionItemMetadata).actionId === "custom.buildTestBench"),
        2000
      );
      const target = items.find((item) => (item as QuickActionItemMetadata).actionId === "custom.buildTestBench");
      assert.ok(target, "Séquence personnalisée introuvable");
      quickPick.selectedItems = [target];
      quickPick.fireAccept();
      await commandPromise;

      assert.deepEqual(
        runOrder,
        ["vitte.build", "vitte.test", "vitte.bench"],
        "La séquence personnalisée n’a pas exécuté toutes les commandes"
      );
    } finally {
      windowAny.createQuickPick = originalCreateQuickPick;
      commandsAny.executeCommand = originalExecuteCommand;
      await cfg.update("quickActions.sequences", undefined, vscode.ConfigurationTarget.Global);
    }
  });

  test("Quick Actions déclenchent bench et refresh diagnostics", async () => {
    const workspace = vscode.workspace.workspaceFolders?.[0];
    if (!workspace) {
      // Tests peuvent tourner sans workspace (ex: CI headless) — on passe dans ce cas.
      return;
    }
    const benchConfigPath = path.join(workspace.uri.fsPath, "vitte.config.json");
    fs.writeFileSync(benchConfigPath, "{}");

    const tracked = new Set<string>(["vitte.bench", "vitte.diagnostics.refresh"]);
    const runOrder: string[] = [];

    const commandsAny = vscode.commands as unknown as {
      executeCommand: (command: string, ...rest: unknown[]) => Thenable<unknown>;
    };
    const originalExecuteCommand = commandsAny.executeCommand.bind(vscode.commands);
    commandsAny.executeCommand = (command: string, ...rest: unknown[]) => {
      if (tracked.has(command)) {
        runOrder.push(command);
        return Promise.resolve(undefined);
      }
      return originalExecuteCommand(command, ...rest);
    };

    const windowAny = vscode.window as unknown as {
      createQuickPick: (options?: vscode.QuickPickOptions) => vscode.QuickPick<vscode.QuickPickItem>;
    };
    const originalCreateQuickPick = windowAny.createQuickPick;
    let createdQuickPick: QuickPickStub<vscode.QuickPickItem> | undefined;
    windowAny.createQuickPick = () => {
      createdQuickPick = new QuickPickStub<vscode.QuickPickItem>();
      return createdQuickPick;
    };

    async function runQuickAction(actionId: string): Promise<void> {
      createdQuickPick = undefined;
      const commandPromise = vscode.commands.executeCommand("vitte.quickActions");
      const quickPick = await waitFor(() => createdQuickPick, 1000);
      const items = await quickPick.waitForItems(
        (list) => list.some((item) => (item as QuickActionItemMetadata).actionId === actionId),
        2000
      );
      const target = items.find((item) => (item as QuickActionItemMetadata).actionId === actionId);
      assert.ok(target, `Action ${actionId} introuvable`);
      quickPick.selectedItems = [target];
      quickPick.fireAccept();
      await commandPromise;
      createdQuickPick = undefined;
    }

    try {
      await runQuickAction("bench");
      await runQuickAction("diagnostics.refresh");
      assert.deepEqual(
        runOrder,
        ["vitte.bench", "vitte.diagnostics.refresh"],
        "Les actions bench/diagnostics n'ont pas été exécutées dans l'ordre attendu"
      );
    } finally {
      commandsAny.executeCommand = originalExecuteCommand;
      windowAny.createQuickPick = originalCreateQuickPick;
      if (fs.existsSync(benchConfigPath)) {
        fs.unlinkSync(benchConfigPath);
      }
    }
  });

  test("Quick Actions toggles profile/incremental", async () => {
    const cfg = vscode.workspace.getConfiguration("vitte");
    const originalProfile = cfg.get<string>("build.profile");
    const originalIncremental = cfg.get<boolean>("build.incremental");
    await cfg.update("build.profile", "dev", vscode.ConfigurationTarget.Global);
    await cfg.update("build.incremental", false, vscode.ConfigurationTarget.Global);

    const commandsAny = vscode.commands as unknown as {
      executeCommand: (command: string, ...rest: unknown[]) => Thenable<unknown>;
    };
    const originalExecuteCommand = commandsAny.executeCommand.bind(vscode.commands);
    const tracked: string[] = [];
    commandsAny.executeCommand = (command: string, ...rest: unknown[]) => {
      if (command === "vitte.switchProfile" || command === "vitte.toggleIncremental") {
        tracked.push(command);
        return Promise.resolve(undefined);
      }
      return originalExecuteCommand(command, ...rest);
    };

    const windowAny = vscode.window as unknown as {
      createQuickPick: (options?: vscode.QuickPickOptions) => vscode.QuickPick<vscode.QuickPickItem>;
    };
    const originalCreateQuickPick = windowAny.createQuickPick;
    let activeQuickPick: QuickPickStub<vscode.QuickPickItem> | undefined;
    windowAny.createQuickPick = () => {
      activeQuickPick = new QuickPickStub<vscode.QuickPickItem>();
      return activeQuickPick;
    };

    try {
      const commandPromise = vscode.commands.executeCommand("vitte.quickActions");
      const quickPick = await waitFor(() => activeQuickPick, 1000);
      const items = await quickPick.waitForItems();
      const profileItem = items.find((item) => (item as QuickActionItemMetadata).label?.includes("Profile"));
      const incrementalItem = items.find((item) => (item as QuickActionItemMetadata).label?.includes("Incremental"));
      assert.ok(profileItem, "Profile toggle not found");
      assert.ok(incrementalItem, "Incremental toggle not found");
      quickPick.selectedItems = [profileItem];
      quickPick.fireAccept();
      await commandPromise;
      const firstStub = activeQuickPick;
      if (firstStub) {
        firstStub.dispose();
        activeQuickPick = undefined;
      }
      const secondRun = vscode.commands.executeCommand("vitte.quickActions");
      const quickPick2 = await waitFor(() => activeQuickPick, 1000);
      quickPick2.selectedItems = [incrementalItem];
      quickPick2.fireAccept();
      await secondRun;
      const secondStub = activeQuickPick;
      if (secondStub) {
        secondStub.dispose();
        activeQuickPick = undefined;
      }

      assert.deepEqual(
        tracked,
        ["vitte.switchProfile", "vitte.toggleIncremental"],
        "Toggles were not executed in order"
      );
    } finally {
      windowAny.createQuickPick = originalCreateQuickPick;
      commandsAny.executeCommand = originalExecuteCommand;
      await cfg.update("build.profile", originalProfile, vscode.ConfigurationTarget.Global);
      await cfg.update("build.incremental", originalIncremental, vscode.ConfigurationTarget.Global);
    }
  });

  test("Quick Actions trigger Next Diagnostic", async () => {
    const commandsAny = vscode.commands as unknown as {
      executeCommand: (command: string, ...rest: unknown[]) => Thenable<unknown>;
    };
    const originalExecuteCommand = commandsAny.executeCommand.bind(vscode.commands);
    let markerCalled = false;
    commandsAny.executeCommand = (command: string, ...rest: unknown[]) => {
      if (command === "editor.action.marker.next") {
        markerCalled = true;
        return Promise.resolve(undefined);
      }
      return originalExecuteCommand(command, ...rest);
    };

    const windowAny = vscode.window as unknown as {
      createQuickPick: (options?: vscode.QuickPickOptions) => vscode.QuickPick<vscode.QuickPickItem>;
    };
    const originalCreateQuickPick = windowAny.createQuickPick;
    let activeQuickPick: QuickPickStub<vscode.QuickPickItem> | undefined;
    windowAny.createQuickPick = () => {
      activeQuickPick = new QuickPickStub<vscode.QuickPickItem>();
      return activeQuickPick;
    };

    try {
      const commandPromise = vscode.commands.executeCommand("vitte.quickActions");
      const quickPick = await waitFor(() => activeQuickPick, 1000);
      const items = await quickPick.waitForItems();
      const diagItem = items.find((item) => (item as QuickActionItemMetadata).label?.includes("Next issue"));
      assert.ok(diagItem, "Next issue action not found");
      quickPick.selectedItems = [diagItem];
      quickPick.fireAccept();
      await commandPromise;
      const diagStub = activeQuickPick;
      if (diagStub) {
        diagStub.dispose();
        activeQuickPick = undefined;
      }
      assert.ok(markerCalled, "Diagnostics navigation command was not executed");
    } finally {
      commandsAny.executeCommand = originalExecuteCommand;
      windowAny.createQuickPick = originalCreateQuickPick;
    }
  });

  test("Go to first error in file moves cursor to earliest error", async () => {
    const document = await vscode.workspace.openTextDocument({
      content: "line0\nline1\nline2\n",
      language: "vitte",
    });
    const editor = await vscode.window.showTextDocument(document, { preview: false });
    editor.selection = new vscode.Selection(new vscode.Position(2, 0), new vscode.Position(2, 0));

    const testCollection = vscode.languages.createDiagnosticCollection("vitte-test-first-error");
    const warning = new vscode.Diagnostic(
      new vscode.Range(0, 0, 0, 5),
      "warning",
      vscode.DiagnosticSeverity.Warning,
    );
    const firstError = new vscode.Diagnostic(
      new vscode.Range(1, 2, 1, 6),
      "first error",
      vscode.DiagnosticSeverity.Error,
    );
    const laterError = new vscode.Diagnostic(
      new vscode.Range(2, 1, 2, 5),
      "later error",
      vscode.DiagnosticSeverity.Error,
    );
    testCollection.set(document.uri, [laterError, warning, firstError]);

    try {
      await waitUntil(() => {
        const list = vscode.languages.getDiagnostics(document.uri);
        return list.some((d) => d.message === "first error");
      }, 2000, 20);

      await vscode.commands.executeCommand("vitte.diagnostics.goToFirstErrorInFile");
      const pos = editor.selection.active;
      assert.equal(pos.line, 1, "Cursor should jump to earliest error line");
      assert.equal(pos.character, 2, "Cursor should jump to earliest error column");
    } finally {
      testCollection.delete(document.uri);
      testCollection.dispose();
      await vscode.commands.executeCommand("workbench.action.closeActiveEditor");
    }
  });

  test("Diagnostics snapshot export writes timestamped JSON", async () => {
    const workspace = vscode.workspace.workspaceFolders?.[0];
    if (!workspace) return;
    const dir = path.join(workspace.uri.fsPath, ".vitte-cache", "diagnostics");
    const listSnapshotFiles = (): string[] => {
      if (!fs.existsSync(dir)) return [];
      return fs.readdirSync(dir).filter((name) => /^diagnostics-snapshot-\d+\.json$/.test(name));
    };
    const before = new Set(listSnapshotFiles());
    const created: string[] = [];

    try {
      await vscode.commands.executeCommand("vitte.diagnostics.exportSnapshot");
      await waitUntil(() => {
        const now = listSnapshotFiles().filter((name) => !before.has(name));
        if (now.length === 0) return false;
        created.splice(0, created.length, ...now);
        return true;
      }, 4000, 50);

      assert.ok(created.length > 0, "Aucun snapshot diagnostics exporté");
      const latest = created
        .map((name) => ({ name, mtime: fs.statSync(path.join(dir, name)).mtimeMs }))
        .sort((a, b) => b.mtime - a.mtime)[0]?.name;
      assert.ok(latest, "Snapshot diagnostics introuvable après export");
      if (!latest) return;
      const filePath = path.join(dir, latest);
      const raw = fs.readFileSync(filePath, "utf8");
      const payload = JSON.parse(raw) as {
        ts?: unknown;
        workspace?: unknown;
        summary?: { errors?: unknown; warnings?: unknown; info?: unknown; hints?: unknown };
        perFile?: unknown;
        perDirectory?: unknown;
      };
      assert.equal(typeof payload.ts, "string", "Le snapshot doit contenir un timestamp ISO");
      assert.equal(payload.workspace, workspace.uri.fsPath, "Le workspace exporté est incorrect");
      assert.equal(typeof payload.summary?.errors, "number");
      assert.equal(typeof payload.summary?.warnings, "number");
      assert.equal(typeof payload.summary?.info, "number");
      assert.equal(typeof payload.summary?.hints, "number");
      assert.ok(Array.isArray(payload.perFile), "`perFile` doit être un tableau");
      assert.ok(Array.isArray(payload.perDirectory), "`perDirectory` doit être un tableau");
    } finally {
      for (const name of created) {
        const fp = path.join(dir, name);
        if (fs.existsSync(fp)) fs.unlinkSync(fp);
      }
    }
  });

  test("Diagnostics explain bundle export writes timestamped JSON", async () => {
    const workspace = vscode.workspace.workspaceFolders?.[0];
    if (!workspace) return;
    const dir = path.join(workspace.uri.fsPath, ".vitte-cache", "diagnostics");
    const listBundleFiles = (): string[] => {
      if (!fs.existsSync(dir)) return [];
      return fs.readdirSync(dir).filter((name) => /^diagnostics-explain-bundle-\d+\.json$/.test(name));
    };
    const before = new Set(listBundleFiles());
    const created: string[] = [];

    try {
      await vscode.commands.executeCommand("vitte.diagnostics.exportExplainBundle");
      await waitUntil(() => {
        const now = listBundleFiles().filter((name) => !before.has(name));
        if (now.length === 0) return false;
        created.splice(0, created.length, ...now);
        return true;
      }, 4000, 50);

      assert.ok(created.length > 0, "Aucun diagnostics explain bundle exporté");
      const latest = created
        .map((name) => ({ name, mtime: fs.statSync(path.join(dir, name)).mtimeMs }))
        .sort((a, b) => b.mtime - a.mtime)[0]?.name;
      assert.ok(latest, "Diagnostics explain bundle introuvable après export");
      if (!latest) return;
      const filePath = path.join(dir, latest);
      const raw = fs.readFileSync(filePath, "utf8");
      const payload = JSON.parse(raw) as {
        ts?: unknown;
        workspace?: unknown;
        schema?: unknown;
        summary?: { errors?: unknown; warnings?: unknown; info?: unknown; hints?: unknown };
        diagnosticHelp?: { requests?: unknown; explainResolved?: unknown; localFallbackResolved?: unknown };
        perFile?: unknown;
        perDirectory?: unknown;
      };
      assert.equal(typeof payload.ts, "string", "Le bundle doit contenir un timestamp ISO");
      assert.equal(payload.workspace, workspace.uri.fsPath, "Le workspace exporté est incorrect");
      assert.equal(payload.schema, "diagnostics_explain_bundle@1");
      assert.equal(typeof payload.summary?.errors, "number");
      assert.equal(typeof payload.summary?.warnings, "number");
      assert.equal(typeof payload.summary?.info, "number");
      assert.equal(typeof payload.summary?.hints, "number");
      assert.equal(typeof payload.diagnosticHelp?.requests, "number");
      assert.equal(typeof payload.diagnosticHelp?.explainResolved, "number");
      assert.equal(typeof payload.diagnosticHelp?.localFallbackResolved, "number");
      assert.ok(Array.isArray(payload.perFile), "`perFile` doit être un tableau");
      assert.ok(Array.isArray(payload.perDirectory), "`perDirectory` doit être un tableau");
    } finally {
      for (const name of created) {
        const fp = path.join(dir, name);
        if (fs.existsSync(fp)) fs.unlinkSync(fp);
      }
    }
  });

  test("E2E: E0001 diagnostic includes non-empty help", async () => {
    const rendered = await vscode.commands.executeCommand<string>(
      "vitte.test.renderDiagnosticMessage",
      "E0001",
      "expected identifier",
    );
    assert.equal(typeof rendered, "string");
    assert.match(
      rendered ?? "",
      /help:\s*\S+/i,
      `Le diagnostic E0001 n'inclut pas de help non vide. Message: ${rendered ?? ""}`,
    );
  });

  test("Compiler-provided remediation is shown once without a second help lookup", async () => {
    const help = "Insert the missing comma at this argument boundary.";
    const rendered = await vscode.commands.executeCommand<string>(
      "vitte.test.renderDiagnosticMessage",
      "E0311",
      "missing comma\nhelp: Insert the missing comma at this argument boundary.",
      { help },
    );
    assert.equal(typeof rendered, "string");
    assert.equal((rendered?.match(/help:\s*Insert the missing comma at this argument boundary\./g) ?? []).length, 1);
    assert.ok(!rendered?.includes("source-aide: external"));
  });

  test("E2E: missing vitte binary falls back to local help", async () => {
    const rendered = await vscode.commands.executeCommand<string>(
      "vitte.test.renderDiagnosticMessage",
      "E0001",
      "expected identifier",
      { bin: "__missing_vitte_binary_for_test__" },
    );
    assert.equal(typeof rendered, "string");
    assert.match(
      rendered ?? "",
      /help:\s*expected identifier;/i,
      `Fallback local help absent quand le binaire vitte est introuvable. Message: ${rendered ?? ""}`,
    );
  });

  test("Observability: tracks explain usage vs local fallback", async () => {
    const before = await vscode.commands.executeCommand<{
      requests?: number;
      explainResolved?: number;
      localFallbackResolved?: number;
      localOnlyResolved?: number;
      unresolved?: number;
      explainUsageRate?: number;
      localFallbackRate?: number;
      localOnlyRate?: number;
    }>("vitte.test.getDiagnosticHelpObservability");
    assert.ok(before, "Snapshot observability initial manquant");

    await vscode.commands.executeCommand<string>("vitte.test.renderDiagnosticMessage", "E0001", "expected identifier");
    await vscode.commands.executeCommand<string>(
      "vitte.test.renderDiagnosticMessage",
      "E0001",
      "expected identifier",
      { bin: "__missing_vitte_binary_for_test__" },
    );

    const after = await vscode.commands.executeCommand<{
      requests?: number;
      explainResolved?: number;
      localFallbackResolved?: number;
      localOnlyResolved?: number;
      unresolved?: number;
      explainUsageRate?: number;
      localFallbackRate?: number;
      localOnlyRate?: number;
    }>("vitte.test.getDiagnosticHelpObservability");
    assert.ok(after, "Snapshot observability final manquant");

    const requestDelta = (after.requests ?? 0) - (before.requests ?? 0);
    assert.ok(requestDelta >= 2, `requests delta attendu >= 2, reçu ${requestDelta}`);
    assert.equal(typeof after.explainUsageRate, "number");
    assert.equal(typeof after.localFallbackRate, "number");
    assert.equal(typeof after.localOnlyRate, "number");
  });

  test("Code actions explain compiler diagnostics without inventing syntax edits", async () => {
    const document = await vscode.workspace.openTextDocument({
      content: "}\n",
      language: "vitte",
    });
    await vscode.window.showTextDocument(document, { preview: false });
    const line0 = document.lineAt(0);
    const range = new vscode.Range(0, 0, 0, Math.max(1, line0.text.length));

    const testCollection = vscode.languages.createDiagnosticCollection("vitte-test-actions");
    const diagnostic = new vscode.Diagnostic(
      range,
      "Unexpected token at top-level",
      vscode.DiagnosticSeverity.Error,
    );
    diagnostic.code = "PARSE:E0007";
    diagnostic.source = "vitte";
    testCollection.set(document.uri, [diagnostic]);

    try {
      await waitUntil(() => {
        const list = vscode.languages.getDiagnostics(document.uri);
        return list.some((d) => {
          const code = d.code;
          const codeText = typeof code === "string" || typeof code === "number" ? String(code) : "";
          return codeText === "PARSE:E0007" && d.source === "vitte";
        });
      }, 3000, 30);

      let explainAction: vscode.CodeAction | undefined;
      await waitUntil(async () => {
        try {
          const actions =
            (await vscode.commands.executeCommand<(vscode.CodeAction | vscode.Command)[]>(
              "vscode.executeCodeActionProvider",
              document.uri,
              range,
            )) ?? [];
          const isExplainCodeAction = (a: vscode.CodeAction | vscode.Command): a is vscode.CodeAction =>
            a instanceof vscode.CodeAction
            && a.command?.command === "vitte.diagnostics.explain"
            && (a.title ?? "").toLowerCase().includes("explain");
          explainAction = actions.find(
            isExplainCodeAction,
          );
          return Boolean(explainAction);
        } catch {
          return false;
        }
      }, 4000, 60);
      assert.ok(explainAction, "La code action Explain this diagnostic est absente");
      assert.notEqual(
        explainAction.kind?.value,
        vscode.CodeActionKind.QuickFix.value,
        "L’explication doit être une action advisory, pas un correctif",
      );
      assert.match(explainAction.title, /^Vitte \(advisory\):/);
      assert.ok(explainAction.title.length <= 80, "Les titres d’action advisory doivent rester courts");
      assert.notEqual(explainAction.isPreferred, true, "Une action informative ne doit jamais être suggérée comme application automatique");

      let openDiagnosticsDocAction: vscode.CodeAction | undefined;
      await waitUntil(async () => {
        try {
          const actions =
            (await vscode.commands.executeCommand<(vscode.CodeAction | vscode.Command)[]>(
              "vscode.executeCodeActionProvider",
              document.uri,
              range,
            )) ?? [];
          const isOpenDiagnosticsDocCodeAction = (a: vscode.CodeAction | vscode.Command): a is vscode.CodeAction =>
            a instanceof vscode.CodeAction
            && a.command?.command === "vitte.diagnostics.openDoc"
            && (a.title ?? "").toLowerCase().includes("open diagnostics doc");
          openDiagnosticsDocAction = actions.find(
            isOpenDiagnosticsDocCodeAction,
          );
          return Boolean(openDiagnosticsDocAction);
        } catch {
          return false;
        }
      }, 4000, 60);
      assert.ok(openDiagnosticsDocAction, "La code action Open diagnostics doc est absente");

      let copyExplainCommandAction: vscode.CodeAction | undefined;
      await waitUntil(async () => {
        try {
          const actions =
            (await vscode.commands.executeCommand<(vscode.CodeAction | vscode.Command)[]>(
              "vscode.executeCodeActionProvider",
              document.uri,
              range,
            )) ?? [];
          const isCopyExplainCommandCodeAction = (a: vscode.CodeAction | vscode.Command): a is vscode.CodeAction =>
            a instanceof vscode.CodeAction
            && a.command?.command === "vitte.diagnostics.copyExplainCommand"
            && (a.title ?? "").toLowerCase().includes("copy explain command");
          copyExplainCommandAction = actions.find(
            isCopyExplainCommandCodeAction,
          );
          return Boolean(copyExplainCommandAction);
        } catch {
          return false;
        }
      }, 4000, 60);
      assert.ok(copyExplainCommandAction, "La code action Copy explain command est absente");

      const allActions =
        (await vscode.commands.executeCommand<(vscode.CodeAction | vscode.Command)[]>(
          "vscode.executeCodeActionProvider",
          document.uri,
          range,
        )) ?? [];
      const vitteActions = allActions.filter((action): action is vscode.CodeAction =>
        action instanceof vscode.CodeAction && action.title.startsWith("Vitte"),
      );
      assert.ok(vitteActions.length >= 3, "Les actions Vitte attendues doivent être présentes");
      for (const action of vitteActions) {
        assert.ok(action.title.length <= 80, `Le titre doit rester bref : ${action.title}`);
        if (action.edit) assert.notEqual(action.isPreferred, true, "Les éditions doivent rester manuelles");
      }

      const quickFixes =
        (await vscode.commands.executeCommand<(vscode.CodeAction | vscode.Command)[]>(
          "vscode.executeCodeActionProvider",
          document.uri,
          range,
          vscode.CodeActionKind.QuickFix.value,
        )) ?? [];
      assert.equal(quickFixes.some(action => action instanceof vscode.CodeAction && action.command?.command?.startsWith("vitte.diagnostics.")),
        false, "Les explications et commandes manuelles ne doivent pas être annoncées comme quick fixes.");

      const actions =
        (await vscode.commands.executeCommand<(vscode.CodeAction | vscode.Command)[]>(
          "vscode.executeCodeActionProvider",
          document.uri,
          range,
        )) ?? [];
      assert.equal(
        actions.some((action) => action instanceof vscode.CodeAction && action.edit !== undefined),
        false,
        "A syntax diagnostic without a compiler-proven edit must not get an invented fix.",
      );
    } finally {
      testCollection.delete(document.uri);
      testCollection.dispose();
      await vscode.commands.executeCommand("workbench.action.closeActiveEditor");
    }
  });

  test("Code actions apply only compiler-marked machine-applicable edits", async () => {
    const text = "proc main() { call(1 2); }";
    const insertion = text.indexOf("2");
    const document = await vscode.workspace.openTextDocument({ content: text, language: "vitte" });
    await vscode.window.showTextDocument(document, { preview: false });
    const range = new vscode.Range(document.positionAt(insertion), document.positionAt(insertion));
    const testCollection = vscode.languages.createDiagnosticCollection("vitte-test-safe-fix");
    const diagnostic = new vscode.Diagnostic(range, "missing comma", vscode.DiagnosticSeverity.Error);
    diagnostic.code = "PARSE:E0311";
    diagnostic.source = "vitte";
    storeCompilerSuggestions(document.uri.toString(), [{
      start: insertion,
      end: insertion,
      source: document.uri.fsPath,
      code: "E0311",
      message: "Insert the missing comma",
      title: "missing comma",
      labels: [],
      related: [],
      help: "Separate arguments with a comma.",
      suggestions: [
        { start: insertion, end: insertion, source: document.uri.fsPath, message: "Insert the missing comma", replacement: ",", applicability: "machine-applicable" },
        { start: insertion, end: insertion, source: document.uri.fsPath, message: "Apply compiler suggestion", replacement: "value", applicability: "machine-applicable" },
        { start: insertion, end: insertion, source: document.uri.fsPath, message: "Try a different argument", replacement: "value", applicability: "maybe-incorrect" },
        { start: 0, end: 0, source: document.uri.fsPath, kind: "add-import", candidate: "pkg::Item", destination: "main.vit", candidateCount: 2, destinationCount: 1, message: "Add an import for a candidate", replacement: "use pkg::Item;\n", applicability: "machine-applicable" },
        { start: 0, end: 0, source: document.uri.fsPath, kind: "add-import", candidate: "pkg::Item", destination: "main.vit", candidateCount: 1, destinationCount: 1, message: "Add the unique import", replacement: "use pkg::Item;\n", applicability: "machine-applicable" },
      ],
    }]);
    testCollection.set(document.uri, [diagnostic]);

    try {
      await waitUntil(() => vscode.languages.getDiagnostics(document.uri).some((d) => d.code === "PARSE:E0311"), 3000, 30);
      const actions =
        (await vscode.commands.executeCommand<(vscode.CodeAction | vscode.Command)[]>(
          "vscode.executeCodeActionProvider",
          document.uri,
          range,
          vscode.CodeActionKind.QuickFix.value,
        )) ?? [];
      const fixes = actions.filter((action): action is vscode.CodeAction =>
        action instanceof vscode.CodeAction && action.edit !== undefined);
      assert.equal(fixes.length, 2, "Only safe edits and compiler-proven unique import targets should be exposed.");
      assert.ok(fixes.every(action => action.kind?.value === vscode.CodeActionKind.QuickFix.value));
      const commaFix = fixes.find(action => action.title.includes("missing comma"));
      const importFix = fixes.find(action => action.title.includes("unique import"));
      assert.ok(commaFix);
      assert.ok(importFix);
      assert.ok(commaFix.title.length <= 80, "Le titre doit résumer l’effet du correctif");
      assert.notEqual(commaFix.isPreferred, true, "Un correctif compilateur ne doit pas être auto-appliqué");
      assert.equal(commaFix.title, "Vitte: Insert the missing comma");
      assert.equal(fixes.some(action => action.title.includes("Apply compiler suggestion")), false, "Un correctif sans effet expliqué est masqué");
      assert.equal(fixes.some(action => action.title.includes("candidate")), false, "ambiguous import candidates are withheld");
      const commaEntry = commaFix.edit?.entries()[0]?.[1][0];
      assert.equal(commaEntry?.newText, ",");
      assert.deepEqual(commaEntry?.range.start, document.positionAt(insertion));
      assert.deepEqual(commaEntry?.range.end, document.positionAt(insertion));
      const importEntry = importFix.edit?.entries()[0]?.[1][0];
      assert.equal(importEntry?.newText, "use pkg::Item;\n");
      assert.deepEqual(importEntry?.range.start, new vscode.Position(0, 0));
    } finally {
      storeCompilerSuggestions(document.uri.toString(), []);
      testCollection.delete(document.uri);
      testCollection.dispose();
      await vscode.commands.executeCommand("workbench.action.closeActiveEditor");
    }
  });

  test("Diagnostics commands ignore malformed arguments", async () => {
    const available = await getRegisteredCommands();
    const maybeRun = async (command: string, ...args: unknown[]) => {
      if (!available.has(command)) return;
      await vscode.commands.executeCommand(command, ...args);
    };
    await assert.doesNotReject(async () => {
      await maybeRun("vitte.diagnostics.open", undefined);
      await maybeRun("vitte.diagnostics.copy", undefined);
      await maybeRun("vitte.diagnostics.explain", undefined);
      await maybeRun("vitte.diagnostics.copyExplainCommand", undefined);
      await maybeRun("vitte.diagnostics.openDoc", undefined);
      await maybeRun("vitte.diagnostics.exportExplainBundle");
      await maybeRun("vitte.diagnostics.refreshHelpCache");
      await maybeRun("vitte.diagnostics.open", { uri: "bad" });
      await maybeRun("vitte.diagnostics.copy", { diagnostic: 42 });
      await maybeRun("vitte.diagnostics.explain", { uri: "bad", diagnostic: null });
      await maybeRun("vitte.diagnostics.copyExplainCommand", { uri: "bad", diagnostic: null });
      await maybeRun("vitte.diagnostics.openDoc", { uri: "bad", diagnostic: null });
    });
  });

  test("VSIX workflow: folder-scoped compiler discovery, save, and toolchain failures", async function () {
    this.timeout(30000);
    const workspaceFolders = vscode.workspace.workspaceFolders ?? [];
    const hostProjectPath = process.env.VITTE_HOST_TEST_FOLDER;
    const expectedCompilerPath = process.env.VITTE_HOST_TEST_COMPILER;
    assert.ok(hostProjectPath && expectedCompilerPath, "The test runner must provide the isolated multi-root fixture.");
    const canonicalPath = (filePath: string): string => {
      const resolved = fs.realpathSync.native(filePath);
      return process.platform === "win32" ? resolved.toLocaleLowerCase("en-US") : resolved;
    };
    const projectRoot = path.resolve(hostProjectPath);
    const canonicalProjectRoot = canonicalPath(projectRoot);
    const folder = workspaceFolders.find((candidate) => canonicalPath(candidate.uri.fsPath) === canonicalProjectRoot);
    assert.ok(folder, `The isolated Vitte project must be an independent workspace root. Open folders: ${workspaceFolders.map((candidate) => candidate.uri.fsPath).join(", ")}`);
    const otherFolder = workspaceFolders.find((candidate) => candidate.uri.toString() !== folder.uri.toString());
    assert.ok(otherFolder, "A second workspace root is required to prove folder-scoped configuration.");
    const otherCompilerPathBefore = vscode.workspace.getConfiguration("vitte", otherFolder.uri).get<string>("compiler.path", "");
    const sourcePath = path.join(folder.uri.fsPath, "src", "main.vit");
    assert.ok(fs.existsSync(sourcePath), "The isolated project source fixture is missing.");
    const initialSource = "proc main() -> int {\n    give 0;\n}\n";
    fs.writeFileSync(sourcePath, initialSource, "utf8");

    const envKeys = ["PATH", "VITTE_BIN_DIR", "VITTE_TOOLCHAIN_ROOT", "VITTE_ROOT", "VITTE_HOME", "VITTE_TEST_NO_SYSTEM_DISCOVERY"] as const;
    const originalEnv = new Map(envKeys.map((key) => [key, process.env[key]]));
    const windowAny = vscode.window as unknown as {
      showQuickPick: (...args: unknown[]) => Thenable<unknown>;
      showErrorMessage: (...args: unknown[]) => Thenable<unknown>;
      showWarningMessage: (...args: unknown[]) => Thenable<unknown>;
    };
    const originalQuickPick = windowAny.showQuickPick;
    const originalError = windowAny.showErrorMessage;
    const originalWarning = windowAny.showWarningMessage;
    let detectedChoice: unknown;
    let errorMessage = "";
    let warningMessage = "";

    try {
      const document = await withTimeout(vscode.workspace.openTextDocument(vscode.Uri.file(sourcePath)), 8000, "open the folder-scoped host fixture");
      assert.equal(document.languageId, "vit");
      const editor = await withTimeout(vscode.window.showTextDocument(document, { preview: false }), 8000, "show the folder-scoped host fixture");
      await withTimeout(editor.edit((edit) => edit.insert(new vscode.Position(1, 0), "    // saved from an unsaved editor buffer\n")), 8000, "edit the unsaved host fixture");
      assert.equal(fs.readFileSync(sourcePath, "utf8"), initialSource, "An edit must remain in the unsaved buffer until save.");
      await withTimeout(document.save(), 8000, "save the host fixture");
      assert.match(fs.readFileSync(sourcePath, "utf8"), /saved from an unsaved editor buffer/);

      const scopedConfig = vscode.workspace.getConfiguration("vitte", folder.uri);
      assert.equal(path.resolve(scopedConfig.get<string>("compiler.path", "")), path.resolve(expectedCompilerPath));
      const otherConfig = vscode.workspace.getConfiguration("vitte", otherFolder.uri);
      assert.equal(otherConfig.get<string>("compiler.path", ""), otherCompilerPathBefore, "A compiler configured in one root must not change another folder's setting.");

      await vscode.commands.executeCommand("vitte.clearRuntimeCache");
      const testApi = api;
      assert.ok(testApi, "Test API is unavailable.");
      const detectedRuntime = await withTimeout(Promise.resolve(testApi.resolveRuntimeForTest(folder.uri.toString())), 8000, "resolve the configured host compiler");
      assert.ok(
        detectedRuntime.found,
        `Configured executable was not discovered: ${detectedRuntime.cliPath ?? "no executable path returned"}`,
      );
      assert.ok(detectedRuntime.cliPath, "The active folder compiler should expose its executable path.");
      assert.equal(canonicalPath(detectedRuntime.cliPath), canonicalPath(expectedCompilerPath), "Compiler discovery should select the configured executable for this folder.");
      try {
        await waitUntil(() => /(?:Path|Chemin):\s*/.test(testApi.getStatusTooltip()), 8000, 50);
      } catch {
        throw new Error(`The status item did not display the active compiler path: ${testApi.getStatusTooltip()}`);
      }
      const statusTooltip = testApi.getStatusTooltip();
      const statusPath = /(?:Path|Chemin):\s*([^\r\n]+)/.exec(statusTooltip)?.[1];
      assert.ok(statusTooltip.includes("Compiler:") || statusTooltip.includes("Compilateur :"), "The status item should identify the active folder compiler.");
      assert.ok(statusPath, `The status item should show the active compiler path: ${statusTooltip}`);
      assert.equal(canonicalPath(statusPath), canonicalPath(detectedRuntime.cliPath), "The status item should identify the compiler selected for this folder.");

      // The VSIX smoke loads this suite from a separate extension path, so its
      // vscode.window wrapper cannot be stubbed from the test extension. Keep
      // UI-interaction assertions in the development-host suite and exercise
      // the installed extension's real discovery path through its test API.
      if (process.env.VITTE_SMOKE_EXTENSIONS_DIR) {
        await scopedConfig.update("compiler.path", path.join(projectRoot, "missing compiler"), vscode.ConfigurationTarget.WorkspaceFolder);
        await scopedConfig.update("toolchain.root", path.join(projectRoot, "missing toolchain"), vscode.ConfigurationTarget.WorkspaceFolder);
        for (const key of ["VITTE_BIN_DIR", "VITTE_TOOLCHAIN_ROOT", "VITTE_ROOT", "VITTE_HOME"] as const) delete process.env[key];
        process.env.VITTE_TEST_NO_SYSTEM_DISCOVERY = "1";
        process.env.PATH = path.join(projectRoot, "empty path");
        await vscode.commands.executeCommand("vitte.clearRuntimeCache");
        const missingRuntime = await withTimeout(Promise.resolve(testApi.resolveRuntimeForTest(folder.uri.toString())), 8000, "resolve the missing host compiler");
        assert.equal(missingRuntime.found, false, `Missing toolchain was unexpectedly resolved: ${missingRuntime.cliPath ?? "no path"}`);
        return;
      }

      windowAny.showQuickPick = ((items: readonly unknown[]) => {
        detectedChoice = items.find((item) => (item as { action?: string }).action === "detected");
        return Promise.resolve(detectedChoice);
      }) as typeof windowAny.showQuickPick;
      await withTimeout(vscode.commands.executeCommand("vitte.selectRuntime", folder.uri.toString()), 8000, "select the configured host compiler");
      assert.ok(detectedChoice, "The configured executable should appear as a discovered compiler.");
      assert.equal(
        path.resolve(scopedConfig.get<string>("compiler.path", "")),
        path.resolve(expectedCompilerPath),
        "Selecting a compiler should persist to the active folder scope.",
      );

      windowAny.showErrorMessage = ((message: unknown) => {
        errorMessage = typeof message === "string" ? message : "";
        return Promise.resolve(undefined);
      }) as typeof windowAny.showErrorMessage;
      await withTimeout(vscode.commands.executeCommand("vitte.check"), 8000, "report an unsupported host compiler");
      assert.match(errorMessage, /not verified/i, "An incompatible compiler version must produce an actionable explanation.");
      assert.ok(errorMessage.includes(folder.name), "Toolchain failures must identify the affected workspace folder.");

      windowAny.showWarningMessage = ((message: unknown) => {
        warningMessage = typeof message === "string" ? message : "";
        return Promise.resolve(undefined);
      }) as typeof windowAny.showWarningMessage;
      await withTimeout(vscode.commands.executeCommand("vitte.testCurrent"), 8000, "report unavailable test discovery");
      assert.match(warningMessage, /no test discovery metadata/i, "Unsupported test discovery must be explained in the UI.");

      await scopedConfig.update("compiler.path", path.join(projectRoot, "missing compiler"), vscode.ConfigurationTarget.WorkspaceFolder);
      await scopedConfig.update("toolchain.root", path.join(projectRoot, "missing toolchain"), vscode.ConfigurationTarget.WorkspaceFolder);
      for (const key of ["VITTE_BIN_DIR", "VITTE_TOOLCHAIN_ROOT", "VITTE_ROOT", "VITTE_HOME"] as const) delete process.env[key];
      process.env.VITTE_TEST_NO_SYSTEM_DISCOVERY = "1";
      process.env.PATH = path.join(projectRoot, "empty path");
      await vscode.commands.executeCommand("vitte.clearRuntimeCache");
      assert.equal(process.env.VSCODE_TESTING, "1");
      assert.equal(process.env.VITTE_TEST_NO_SYSTEM_DISCOVERY, "1");
      const missingRuntime = await testApi.resolveRuntimeForTest(folder.uri.toString());
      assert.equal(missingRuntime.found, false, `The test fixture must hide system compilers; found ${missingRuntime.cliPath ?? "no path"}.`);
      errorMessage = "";
      await vscode.commands.executeCommand("vitte.check");
      assert.match(errorMessage, /compiler (?:was )?not found/i, `Missing compiler discovery must give a repair path: ${errorMessage}`);
    } finally {
      windowAny.showQuickPick = originalQuickPick;
      windowAny.showErrorMessage = originalError;
      windowAny.showWarningMessage = originalWarning;
      for (const key of envKeys) {
        const value = originalEnv.get(key);
        if (value === undefined) delete process.env[key];
        else process.env[key] = value;
      }
      await vscode.commands.executeCommand("workbench.action.closeActiveEditor");
      await vscode.commands.executeCommand("vitte.clearRuntimeCache");
    }
  });

  test("Extension host test shuts down language services cleanly", async () => {
    const testApi = api;
    assert.ok(testApi, "Test API is unavailable.");
    await testApi.shutdownForTest();
    assert.equal(testApi.getClientState(), undefined, "Shutdown must release the active language client.");
  });
});

interface QuickActionItemMetadata extends vscode.QuickPickItem {
  readonly actionId?: string;
}

async function waitFor<T>(
  resolver: () => T | undefined,
  timeout = 1000,
  step = 10
): Promise<T> {
  const start = Date.now();
  while (Date.now() - start < timeout) {
    const value = resolver();
    if (value !== undefined) return value;
    await new Promise((resolve) => setTimeout(resolve, step));
  }
  throw new Error("Timed out waiting for value");
}

async function withTimeout<T>(promise: Thenable<T>, timeout: number, label: string): Promise<T> {
  let timer: NodeJS.Timeout | undefined;
  try {
    return await Promise.race([
      Promise.resolve(promise),
      new Promise<T>((_resolve, reject) => {
        timer = setTimeout(() => reject(new Error(`Timed out waiting for ${label}`)), timeout);
      }),
    ]);
  } finally {
    if (timer) clearTimeout(timer);
  }
}

class QuickPickStub<T extends vscode.QuickPickItem> implements vscode.QuickPick<T> {
  private readonly acceptEmitter = new vscode.EventEmitter<void>();
  private readonly hideEmitter = new vscode.EventEmitter<void>();
  private readonly selectionEmitter = new vscode.EventEmitter<readonly T[]>();
  private readonly valueEmitter = new vscode.EventEmitter<string>();
  private readonly activeEmitter = new vscode.EventEmitter<readonly T[]>();
  private readonly buttonEmitter = new vscode.EventEmitter<vscode.QuickInputButton>();
  private readonly itemButtonEmitter = new vscode.EventEmitter<vscode.QuickPickItemButtonEvent<T>>();
  private readonly itemsEmitter = new vscode.EventEmitter<readonly T[]>();

  private _items: readonly T[] = [];
  private _selectedItems: readonly T[] = [];
  private _buttons: readonly vscode.QuickInputButton[] = [];
  private _activeItems: readonly T[] = [];

  public title: string | undefined;
  public step: number | undefined;
  public totalSteps: number | undefined;
  public enabled = true;
  public busy = false;
  public ignoreFocusOut = true;
  public canSelectMany = false;
  public matchOnDescription = true;
  public matchOnDetail = false;
  public keepScrollPosition = false;
  public placeholder: string | undefined;
  public value = "";
  public sortByLabel = true;

  public get items(): readonly T[] {
    return this._items;
  }
  public set items(value: readonly T[]) {
    this._items = value;
    this.itemsEmitter.fire(value);
  }

  public get buttons(): readonly vscode.QuickInputButton[] {
    return this._buttons;
  }
  public set buttons(value: readonly vscode.QuickInputButton[]) {
    this._buttons = value;
  }

  public get selectedItems(): readonly T[] {
    return this._selectedItems;
  }
  public set selectedItems(value: readonly T[]) {
    this._selectedItems = value;
    this.selectionEmitter.fire(value);
  }

  public get activeItems(): readonly T[] {
    return this._activeItems;
  }
  public set activeItems(value: readonly T[]) {
    this._activeItems = value;
    this.activeEmitter.fire(value);
  }

  public onDidAccept = this.acceptEmitter.event;
  public onDidHide = this.hideEmitter.event;
  public onDidChangeSelection = this.selectionEmitter.event;
  public onDidChangeValue = this.valueEmitter.event;
  public onDidChangeActive = this.activeEmitter.event;
  public onDidTriggerButton = this.buttonEmitter.event;
  public onDidTriggerItemButton = this.itemButtonEmitter.event;

  show(): void {
    /* no-op */
  }

  hide(): void {
    this.hideEmitter.fire();
  }

  dispose(): void {
    this.acceptEmitter.dispose();
    this.hideEmitter.dispose();
    this.selectionEmitter.dispose();
    this.valueEmitter.dispose();
    this.activeEmitter.dispose();
    this.buttonEmitter.dispose();
    this.itemButtonEmitter.dispose();
    this.itemsEmitter.dispose();
  }

  fireAccept(): void {
    this.acceptEmitter.fire();
  }

  waitForItems(predicate?: (items: readonly T[]) => boolean, timeout = 2000): Promise<readonly T[]> {
    const check = predicate ?? ((list: readonly T[]) => list.length > 0);
    if (check(this._items)) {
      return Promise.resolve(this._items);
    }
    return new Promise((resolve, reject) => {
      const disposable = this.itemsEmitter.event((value) => {
        if (check(value)) {
          disposable.dispose();
          clearTimeout(timer);
          resolve(value);
        }
      });
      const timer = setTimeout(() => {
        disposable.dispose();
        reject(new Error("QuickPick items not populated in time"));
      }, timeout);
    });
  }

}
