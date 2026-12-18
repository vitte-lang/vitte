const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const Parser = require('tree-sitter');
const language = require('../..');
const parser = new Parser();
parser.setLanguage(language);
const source = 'proc main()\n    mut value: i32 = 42\n    if value > 0\n        println("ok")\n';
const tree = parser.parse(source);
assert.equal(tree.rootNode.hasError, false);
assert.ok(language.nodeTypeInfo.length > 0);
assert.equal(parser.parse('proc main() { println("old"); }').rootNode.hasError, true);
for (const name of ['highlights', 'injections']) {
  const query = new Parser.Query(language, fs.readFileSync(path.join(__dirname, '../../queries', name + '.scm'), 'utf8'));
  query.captures(tree.rootNode);
}
console.log('Node binding and queries OK');
