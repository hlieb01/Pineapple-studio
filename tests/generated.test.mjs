import fs from "node:fs";
import path from "node:path";
import vm from "node:vm";
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";

const base=process.argv[2];
const latest=fs.readdirSync(base).filter(x=>/^\d+$/.test(x)).sort((a,b)=>BigInt(a)<BigInt(b)?-1:1).at(-1);
assert.ok(latest,"No generated test project");
const root=path.join(base,latest);
const preview=fs.readFileSync(path.join(root,".pineapple","gpu-preview.html"),"utf8");
const script=preview.match(/<script>([\s\S]*?)<\/script>/);
assert.ok(script,"Missing preview script");
new vm.Script(script[1],{filename:"gpu-preview.js"});
const next=path.join(root,"NextGame");
for(const name of ["package.json","tsconfig.json"]) JSON.parse(fs.readFileSync(path.join(next,name),"utf8"));
for(const file of ["public/pineapple-loader.js","src/gpu.js","src/pineapple-kit.js"]) {
    const result=spawnSync(process.execPath,["--check",path.join(next,file)],{encoding:"utf8"});
    assert.equal(result.status,0,result.stderr);
}
console.log("Generated preview and JavaScript syntax checked.");
