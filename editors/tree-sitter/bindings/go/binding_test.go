package tree_sitter_vitte_test

import (
	"testing"

	tree_sitter "github.com/smacker/go-tree-sitter"
	tree_sitter_vitte "github.com/vitte-lang/vitte-core/editors/tree-sitter/bindings/go"
)

func TestCanLoadGrammar(t *testing.T) {
	language := tree_sitter.NewLanguage(tree_sitter_vitte.Language())
	parser := tree_sitter.NewParser()
	defer parser.Close()
	parser.SetLanguage(language)
	tree := parser.Parse(nil, []byte("proc main()\n    mut value: i32 = 42\n    if value > 0\n        println(\"ok\")\n"))
	defer tree.Close()
	if tree.RootNode().HasError() {
		t.Fatal("Vitte source failed to parse")
	}
	oldBraces := parser.Parse(nil, []byte("proc main() { println(\"old\"); }"))
	defer oldBraces.Close()
	if !oldBraces.RootNode().HasError() {
		t.Fatal("old brace-delimited syntax was accepted")
	}
	if language == nil {
		t.Errorf("Error loading Vitte grammar")
	}
}
