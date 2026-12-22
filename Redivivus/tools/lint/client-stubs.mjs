// The Pandemonium Event is part of the server build only (Redivivus/Server/PandemoniumEvent.h).
// This reads the recovered sources as a client build compiles them, with every
// `#if D2_TARGET_SERVER` branch taken out, and fails when anything of the event is left or when one
// of 1.14d's five empty functions is no longer empty.
//
//   node Redivivus/tools/lint/client-stubs.mjs [repo root]
import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';

const root = process.argv[2] ?? '.';
const stubs = [
  ['Source/D2Game/Monster/Ai/AI.cpp', 'ThinkUberMephisto', ''],
  ['Source/D2Game/Monster/Ai/AiThink4.cpp', 'ThinkUberDiablo', ''],
  ['Source/D2Game/Monster/Ai/Baal.cpp', 'ThinkUberBaal', ''],
  ['Source/D2Game/Quests/A1Q4.cpp', 'CubeSpecialOutputQuest', 'return 0;'],
  ['Source/D2Game/Quests/A1Q4.cpp', 'CubeSpecialOutputQuest2', 'return 0;'],
];

// The lines a client build keeps: `#if D2_TARGET_SERVER` is false, its `#else` is taken.
function clientView(text) {
  const kept = [];
  const open = []; // per open conditional: null, or whether a server one's current branch is kept
  for (const line of text.split('\n')) {
    const directive = /^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b\s*(.*)/.exec(line);
    if (directive) {
      const [, word, rest] = directive;
      const server = open.length > 0 && open[open.length - 1] !== null;
      if (word.startsWith('if')) {
        const isServer = word === 'if' && rest.trim() === 'D2_TARGET_SERVER';
        open.push(isServer ? false : null);
        if (isServer) continue;
      } else if (word === 'endif') {
        if (open.pop() !== null) continue;
      } else if (server) {
        open[open.length - 1] = word === 'else';
        continue;
      }
    }
    if (!open.includes(false)) kept.push(line);
  }
  return kept.join('\n');
}

let failures = 0;
const fail = (message) => {
  console.error(message);
  failures++;
};

for (const entry of readdirSync(join(root, 'Source'), { recursive: true })) {
  if (!/\.(cpp|h)$/.test(entry)) continue;
  const text = readFileSync(join(root, 'Source', entry), 'utf8');
  if (text.includes('PandemoniumEvent') && clientView(text).includes('PandemoniumEvent')) {
    fail(`Source/${entry}: the Pandemonium Event is reached without D2_TARGET_SERVER`);
  }
}
for (const [file, name, body] of stubs) {
  const view = clientView(readFileSync(join(root, file), 'utf8'));
  const found = new RegExp(`__fastcall ${name}\\([^)]*\\) \\{([^}]*)\\}`).exec(view);
  if (!found) fail(`${file}: ${name} was not found`);
  else if (found[1].trim() !== body) fail(`${file}: ${name} is not 1.14d's in a client build: ${found[1].trim()}`);
}
if (failures) process.exit(1);
console.log(`client-stubs: ${stubs.length} functions as in 1.14d, nothing of the event outside the server build`);
