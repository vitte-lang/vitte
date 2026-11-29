/**
 * Mot par mot catalog mirrored from docs/reference/mots-cles.html.
 * It powers both completion details and hover help in the VS Code language server.
 */
import { CONTEXTUAL_KEYWORDS, DEPRECATED_KEYWORDS, KEYWORDS } from "./languageFacts.js";

export interface KeywordDocumentation {
  summary: string;
  editorStatus: string;
}

export const KEYWORD_DOCUMENTATION = {
  "space": { summary: "Déclare le module associé au fichier, par exemple `space math::vector;`.", editorStatus: "Production EBNF · VS Code — mot-clé et complétion de chemin de module." },
  "use": { summary: "Importe un module ou des noms ; accepte un alias `as`, un groupe ou un glob.", editorStatus: "Production EBNF · VS Code — mot-clé et complétion d’import lorsque la racine est résolue." },
  "export": { summary: "Rend une déclaration publique ou réexporte un chemin, un groupe de noms ou un glob.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "share": { summary: "Orthographe réservée par le lexer canonique ; aucune production EBNF ne définit son emploi actuel.", editorStatus: "Token seul · VS Code — mot-clé." },
  "const": { summary: "Déclare une valeur constante de module ; peut aussi qualifier un paramètre générique constant.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "static": { summary: "Déclare une valeur de stockage de module ; la forme `static mut` demande une valeur modifiable.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "global": { summary: "Mot de déclaration dans TextMate.", editorStatus: "Absent de la liste EBNF ; aucune déclaration canonique établie." },
  "region": { summary: "Orthographe réservée par le lexer canonique ; aucune production EBNF ne définit son emploi actuel.", editorStatus: "Token seul · VS Code — mot-clé." },
  "type": { summary: "Déclare un alias de type, éventuellement générique et contraint.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "opaque": { summary: "Déclare un type dont la représentation est cachée ; `opaque type Nom;` est également prévu.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "extern": { summary: "Déclare une procédure fournie par l’environnement hôte, éventuellement avec une convention ou bibliothèque externe.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "form": { summary: "Déclare une forme composée de champs nommés.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "pick": { summary: "Déclare un type à variantes, éventuellement porteuses de valeurs.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "trait": { summary: "Déclare un contrat de méthodes ou de types associés.", editorStatus: "Production EBNF · VS Code — mot-clé. La résolution et le dispatch du compilateur ont leur propre portée de support." },
  "impl": { summary: "Déclare des fonctions associées ou l’implémentation d’un trait pour un type.", editorStatus: "Production EBNF · VS Code — mot-clé. Les méthodes associées ne sont pas toutes offertes par la complétion." },
  "proc": { summary: "Déclare une procédure ou un type de procédure.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "intrinsic": { summary: "Déclare une procédure intrinsèque fournie par le compilateur.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "compiler": { summary: "Segment réservé de chemin, utilisable dans les chemins de module reconnus.", editorStatus: "Production EBNF de chemin · VS Code — mot-clé." },
  "query": { summary: "Mot de déclaration d’outil/compiler dans TextMate.", editorStatus: "Absent de la liste EBNF ; aucune déclaration canonique établie." },
  "pass": { summary: "Mot de déclaration d’outil/compiler dans TextMate.", editorStatus: "Absent de la liste EBNF ; aucune déclaration canonique établie." },
  "backend": { summary: "Mot de déclaration d’outil/compiler dans TextMate.", editorStatus: "Absent de la liste EBNF ; aucune déclaration canonique établie." },
  "diagnostic": { summary: "Segment réservé de chemin, utilisable dans les chemins de module reconnus.", editorStatus: "Production EBNF de chemin · VS Code — mot-clé." },
  "macro": { summary: "Déclare une macro avec paramètres et corps.", editorStatus: "Production EBNF · VS Code — mot-clé. Le développement des macros reste expérimental selon la matrice de support." },
  "comptime": { summary: "Modificateur de déclaration pour une forme associée au calcul à la compilation.", editorStatus: "Production EBNF · VS Code — mot-clé. La règle syntaxique ne garantit pas une exécution à la compilation." },
  "static_assert": { summary: "Mot de déclaration dans TextMate.", editorStatus: "Absent de la liste EBNF ; aucune instruction/assertion statique canonique établie." },
  "test": { summary: "Déclare un bloc de test dans le langage.", editorStatus: "Production EBNF · VS Code — mot-clé. Le CLI ne fournit pas de découverte native pour Test Explorer ; voir CLI." },
  "bench": { summary: "Orthographe réservée par le lexer canonique ; aucune déclaration EBNF de benchmark ne l’emploie.", editorStatus: "Token seul · VS Code — mot-clé." },
  "entry": { summary: "Orthographe réservée par le lexer canonique ; aucune déclaration EBNF de point d’entrée ne l’emploie.", editorStatus: "Token seul · VS Code — mot-clé." },
  "pub": { summary: "Modificateur de visibilité publique d’une déclaration.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "priv": { summary: "Mot de visibilité dans TextMate.", editorStatus: "Absent de la liste EBNF ; la visibilité canonique est décrite par les déclarations et exports." },
  "unsafe": { summary: "Ouvre un bloc dont la responsabilité de sûreté revient au code appelant.", editorStatus: "Production EBNF · VS Code — mot-clé. Le mot ne signifie pas qu’une analyse mémoire complète est faite." },
  "async": { summary: "Modificateur de déclaration pour une procédure asynchrone.", editorStatus: "Production EBNF · VS Code — mot-clé. La présence syntaxique ne garantit pas un runtime async." },
  "inline": { summary: "Modificateur de procédure.", editorStatus: "Absent de la liste EBNF ; aucune garantie de génération de code." },
  "noinline": { summary: "Modificateur de procédure.", editorStatus: "Absent de la liste EBNF ; aucune garantie de génération de code." },
  "naked": { summary: "Modificateur de procédure.", editorStatus: "Absent de la liste EBNF ; aucune garantie de génération de code." },
  "interrupt": { summary: "Modificateur de procédure/système.", editorStatus: "Absent de la liste EBNF ; aucune syntaxe canonique établie." },
  "where": { summary: "Introduit des contraintes de type ou des prédicats sur des paramètres génériques.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "effects": { summary: "Mot d’opérateur ou de contrainte.", editorStatus: "Absent de la liste EBNF ; aucune clause canonique établie." },
  "requires": { summary: "Introduit une précondition d’une procédure.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "ensures": { summary: "Introduit une postcondition d’une procédure.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "operator": { summary: "Mot de déclaration/opérateur dans TextMate.", editorStatus: "Absent de la liste EBNF ; aucune déclaration canonique d’opérateur établie." },
  "noexcept": { summary: "Mot d’opérateur/contrainte.", editorStatus: "Absent de la liste EBNF ; aucune clause canonique établie." },
  "as": { summary: "Introduit un alias d’import ou une conversion de type.", editorStatus: "Production EBNF · VS Code — mot-clé/opérateur mot." },
  "for": { summary: "Introduit une boucle sur un motif et une expression de séquence.", editorStatus: "Production EBNF · VS Code — mot-clé. Les types de séquence et les backends n’ont pas tous la même couverture." },
  "at": { summary: "Opérateur mot.", editorStatus: "Absent de la liste EBNF ; aucune syntaxe canonique établie." },
  "let": { summary: "Crée une liaison locale, avec type et valeur initiale facultatifs selon la forme.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "set": { summary: "Introduit une instruction d’affectation, par exemple `set compteur = compteur + 1;`.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "give": { summary: "Mot de contrôle ; l’extension le colore comme une instruction de retour.", editorStatus: "Legacy : l’EBNF le mentionne seulement comme token d’un ancien lexer C. Préférez `return`." },
  "return": { summary: "Quitte la procédure courante, avec une valeur de retour facultative.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "try": { summary: "Mot de contrôle dans TextMate.", editorStatus: "Absent de la liste EBNF ; aucune syntaxe canonique établie." },
  "defer": { summary: "Reporte une expression ou un bloc au moment où le bloc courant se termine.", editorStatus: "Production EBNF · VS Code — mot-clé. Voir les preuves d’ordre d’exécution dans Instructions." },
  "asm": { summary: "Introduit une forme d’assembleur inline.", editorStatus: "Production EBNF · VS Code — mot-clé. Les contraintes de backend et d’architecture s’appliquent." },
  "emit": { summary: "Mot de contrôle dans TextMate.", editorStatus: "Absent de la liste EBNF ; aucune instruction canonique établie." },
  "assert": { summary: "Vérifie qu’une expression est vraie ; le dépôt documente aussi un builtin d’assertion.", editorStatus: "Production EBNF · VS Code — mot-clé. L’exécution et les diagnostics dépendent du chemin compilateur." },
  "panic": { summary: "Appel intégré classé aussi parmi les mots de contrôle par l’extension.", editorStatus: "Absent des productions EBNF ; le registre bootstrap et les preuves runtime ont une portée distincte." },
  "unreachable": { summary: "Mot de contrôle dans TextMate.", editorStatus: "Absent des productions EBNF ; l’existence d’un builtin ou helper ne donne pas une syntaxe spéciale." },
  "if": { summary: "Commence une branche conditionnelle ou une expression conditionnelle.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "elif": { summary: "Ajoute une condition après `if` dans une chaîne de branches.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "else": { summary: "Introduit la branche de repli d’un `if`, ou le motif de repli prévu par les règles de motifs.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "while": { summary: "Répète un bloc tant que sa condition reste vraie.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "loop": { summary: "Introduit une boucle sans condition dans l’en-tête.", editorStatus: "Production EBNF · VS Code — mot-clé. Vérifiez la matrice avant de compter sur la compilation de ce cas." },
  "in": { summary: "Sépare le motif de boucle `for` de l’expression parcourue.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "break": { summary: "Quitte la boucle courante.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "continue": { summary: "Passe au cycle suivant de la boucle courante.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "select": { summary: "Orthographe réservée par le lexer canonique ; aucune instruction de sélection EBNF ne l’emploie.", editorStatus: "Token seul · VS Code — mot-clé." },
  "when": { summary: "Orthographe réservée par le lexer canonique ; aucune clause EBNF `when` ne l’emploie.", editorStatus: "Token seul · VS Code — mot-clé." },
  "match": { summary: "Ouvre une sélection par motifs et variantes.", editorStatus: "Production EBNF · VS Code — mot-clé. Les motifs acceptés doivent être vérifiés dans les fiches du frontend." },
  "case": { summary: "Préfixe facultatif d’un bras de `match`.", editorStatus: "Production EBNF · VS Code — mot-clé." },
  "with": { summary: "Mot de contrôle dans TextMate.", editorStatus: "Absent de la liste EBNF ; aucune instruction canonique établie." },
  "critical": { summary: "Orthographe réservée par le lexer canonique ; aucune production EBNF ne définit un bloc critique.", editorStatus: "Token seul · VS Code — mot-clé." },
  "mut": { summary: "Marque une liaison, un paramètre, un motif ou un pointeur comme modifiable selon le contexte.", editorStatus: "Production EBNF · VS Code — mot-clé/modificateur." },
  "owned": { summary: "Marque un mode de paramètre propriétaire dans la liste de paramètres.", editorStatus: "Production EBNF · VS Code — modificateur. L’EBNF décrit la position ; elle ne garantit pas une vérification complète de propriété." },
  "borrow": { summary: "Marque un mode de paramètre emprunté dans la liste de paramètres.", editorStatus: "Production EBNF · VS Code — modificateur. L’EBNF ne prouve pas une analyse complète des durées de vie." },
  "move": { summary: "Marque un paramètre ou une expression comme transfert de valeur dans les formes prévues.", editorStatus: "Production EBNF · VS Code — mot-clé/modificateur." },
  "await": { summary: "Opérateur unaire d’attente d’une valeur asynchrone.", editorStatus: "Production EBNF · VS Code — mot-clé. Son exécution n’est pas établie par la coloration." },
  "not": { summary: "Opérateur logique unaire de négation.", editorStatus: "Production EBNF · VS Code — opérateur mot." },
  "and": { summary: "Opérateur logique ET, équivalent mot de la forme symbolique `&&` dans la grammaire.", editorStatus: "Production EBNF · VS Code — opérateur mot." },
  "or": { summary: "Opérateur logique OU, équivalent mot de la forme symbolique `||`.", editorStatus: "Production EBNF · VS Code — opérateur mot." },
  "is": { summary: "Orthographe réservée par le lexer canonique ; aucune expression EBNF `is` ne l’emploie.", editorStatus: "Token seul · VS Code — opérateur mot." },
  "self": { summary: "Nom du récepteur courant dans une méthode ou forme de motif associée.", editorStatus: "Production EBNF · VS Code — mot-clé/opérateur mot." },
  "ref": { summary: "Marque une référence dans les types, motifs ou expressions concernés.", editorStatus: "Production EBNF · VS Code — mot-clé/opérateur mot." },
  "dyn": { summary: "Mot d’opérateur/type dans TextMate.", editorStatus: "Absent de la liste EBNF ; aucune syntaxe canonique établie." },
  "sizeof": { summary: "Expression intégrée qui demande la taille d’un type ou d’une expression.", editorStatus: "Production EBNF · VS Code — builtin mis en couleur et aussi suggéré par le vocabulaire du serveur." },
  "alignof": { summary: "Expression intégrée qui demande l’alignement d’un type.", editorStatus: "Production EBNF · VS Code — builtin mis en couleur et aussi suggéré par le vocabulaire du serveur." },
  "offsetof": { summary: "Builtin de langage mis en couleur par TextMate.", editorStatus: "Absent de la liste EBNF actuelle ; la coloration ne prouve pas une expression compilée." },
  "typeof": { summary: "Builtin de langage mis en couleur par TextMate.", editorStatus: "Absent de la liste EBNF actuelle ; la coloration ne prouve pas une expression compilée." },
  "nameof": { summary: "Builtin de langage mis en couleur par TextMate.", editorStatus: "Absent de la liste EBNF actuelle ; la coloration ne prouve pas une expression compilée." },
  "map": { summary: "Type ou symbole de collection dans TextMate ; aussi présent dans le vocabulaire serveur.", editorStatus: "Absent de la liste EBNF des mots réservés ; la disponibilité du type dépend des modules et du compilateur." },
  "resource": { summary: "Type de collection dans TextMate.", editorStatus: "Absent de la liste EBNF des mots réservés ; la disponibilité dépend du type ou module ciblé." },
  "volatile": { summary: "Qualifie le type de pointeur dans la forme décrite par l’EBNF.", editorStatus: "Production EBNF · VS Code — modificateur." },
  "atomic": { summary: "Modificateur de stockage/système.", editorStatus: "Absent de la liste EBNF ; aucune syntaxe canonique établie." },
  "user": { summary: "Modificateur de stockage/système.", editorStatus: "Absent de la liste EBNF ; aucune syntaxe canonique établie." },
  "kernel": { summary: "Orthographe réservée par le lexer canonique ; aucune production EBNF de noyau ne l’emploie.", editorStatus: "Token seul · VS Code — modificateur." },
  "phys": { summary: "Modificateur de stockage/système.", editorStatus: "Absent de la liste EBNF ; aucune syntaxe canonique établie." },
  "mmio": { summary: "Modificateur de stockage/système.", editorStatus: "Absent de la liste EBNF ; aucune syntaxe canonique établie." },
  "dma": { summary: "Modificateur de stockage/système.", editorStatus: "Absent de la liste EBNF ; aucune syntaxe canonique établie." },
} satisfies Record<(typeof KEYWORDS)[number], KeywordDocumentation>;

const CONTEXTUAL_DOCUMENTATION: Record<(typeof CONTEXTUAL_KEYWORDS)[number], KeywordDocumentation> = {
  C: { summary: "Convention d’interopérabilité utilisée dans certaines déclarations externes.", editorStatus: "Mot contextuel coloré par l’extension ; il n’est pas réservé par la grammaire canonique." },
  sysv64: { summary: "Nom de convention d’appel ou de cible système selon le contexte.", editorStatus: "Mot contextuel reconnu par l’éditeur ; aucune règle générale de la grammaire ne le réserve." },
  win64: { summary: "Nom de convention d’appel ou de cible Windows selon le contexte.", editorStatus: "Mot contextuel reconnu par l’éditeur ; aucune règle générale de la grammaire ne le réserve." },
  package: { summary: "Terme de vocabulaire éditeur lié aux packages.", editorStatus: "Mot contextuel ; il n’est pas réservé par la grammaire canonique." },
  module: { summary: "Terme de vocabulaire éditeur pour un module ; la déclaration canonique d’espace utilise space.", editorStatus: "Mot contextuel ; il n’est pas réservé par la grammaire canonique." },
  super: { summary: "Nom contextuel de portée parente dans le vocabulaire de l’éditeur.", editorStatus: "Mot contextuel ; aucune syntaxe canonique n’est établie." },
  stack: { summary: "Catégorie de mémoire pile reconnue dans le vocabulaire de l’éditeur.", editorStatus: "Mot contextuel ; syntaxe compilateur non établie." },
  heap: { summary: "Catégorie de mémoire tas reconnue dans le vocabulaire de l’éditeur.", editorStatus: "Mot contextuel ; syntaxe compilateur non établie." },
  arena: { summary: "Catégorie de mémoire arène reconnue dans le vocabulaire de l’éditeur.", editorStatus: "Mot contextuel ; syntaxe compilateur non établie." },
  Self: { summary: "Nom de type représentant le type courant dans un contexte de méthode.", editorStatus: "Type contextuel côté serveur, distinct du mot self en minuscules." },
};

const DEPRECATED_DOCUMENTATION: Record<(typeof DEPRECATED_KEYWORDS)[number] | "union" | "bits", KeywordDocumentation> = {
  class: { summary: "Ancienne orthographe de déclaration de classe.", editorStatus: "Mot marqué obsolète ; aucune déclaration de classe n’est définie par l’EBNF actuelle." },
  union: { summary: "Ancienne orthographe de déclaration d’union.", editorStatus: "Coloration obsolète ; absent du vocabulaire de complétion normal et de la liste canonique." },
  bits: { summary: "Ancienne orthographe pour une déclaration de bits.", editorStatus: "Coloration obsolète ; absent du vocabulaire de complétion normal et de la liste canonique." },
  flags: { summary: "Ancienne orthographe d’une déclaration de flags.", editorStatus: "Mot marqué obsolète ; aucune déclaration de flags n’est définie par l’EBNF actuelle." },
};

const LEGACY_DOCUMENTATION: Record<string, KeywordDocumentation> = {
  give: { summary: "Ancienne forme de retour depuis une procédure.", editorStatus: "L’EBNF ne le mentionne que comme token d’un ancien lexer C ; préférez return." },
};

export function getKeywordDocumentation(word: string): KeywordDocumentation | undefined {
  const ownValue = <T extends object>(record: T): KeywordDocumentation | undefined =>
    Object.prototype.hasOwnProperty.call(record, word)
      ? (record as Record<string, KeywordDocumentation>)[word]
      : undefined;
  return ownValue(KEYWORD_DOCUMENTATION)
    ?? ownValue(CONTEXTUAL_DOCUMENTATION)
    ?? ownValue(DEPRECATED_DOCUMENTATION)
    ?? ownValue(LEGACY_DOCUMENTATION);
}

export function keywordDocumentationMarkdown(word: string): string | undefined {
  const documentation = getKeywordDocumentation(word);
  if (!documentation) return undefined;
  return `**${word}** — ${documentation.summary}\n\n**Statut dans l’éditeur et la grammaire :** ${documentation.editorStatus}\n\nLa complétion et la coloration décrivent le support de l’extension ; elles ne garantissent pas à elles seules que le compilateur accepte ou exécute cette forme.`;
}
