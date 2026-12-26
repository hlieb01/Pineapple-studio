import test from "node:test";
import assert from "node:assert/strict";
import * as k from "../src/runtime/pineapple-kit.js";

test("API exports at least 200 callable functions", () => {
    assert.ok(Object.keys(k).length >= 200);
    assert.ok(Object.entries(k).filter(([name])=>name!=="pal").every(([,v]) => typeof v === "function"));
});
test("math and vectors", () => {
    assert.equal(k.clamp(12,0,10),10);
    assert.equal(k.wrap(-1,0,5),4);
    assert.equal(k.gcd(18,24),6);
    assert.deepEqual(k.v2Add(k.vec2(1,2),k.vec2(3,4)),k.vec2(4,6));
    assert.deepEqual(k.v3Cross(k.vec3(1,0,0),k.vec3(0,1,0)),k.vec3(0,0,1));
    assert.equal(k.v3Length(k.v3Normalize(k.vec3(0,3,0))),1);
});
test("geometry and collision", () => {
    assert.equal(k.circleRectOverlap(k.circle(2,2,1),k.rect(0,0,1,1)),false);
    assert.equal(k.pointInPolygon(k.vec2(.5,.5),[k.vec2(0,0),k.vec2(1,0),k.vec2(1,1),k.vec2(0,1)]),true);
    assert.deepEqual(k.segmentIntersection(k.vec2(0,0),k.vec2(2,2),k.vec2(0,2),k.vec2(2,0)),k.vec2(1,1));
    assert.equal(k.boxesOverlap(k.box3(k.vec3(),k.vec3(1,1,1)),k.box3(k.vec3(2,2,2),k.vec3(3,3,3))),false);
});
test("color conversion and random", () => {
    assert.equal(k.colorToHex(k.colorFromHex("#f08")),"#ff0088");
    assert.equal(k.colorToHex(k.hsvToRgb(0,1,1)),"#ff0000");
    const a=k.seededRandom(42), b=k.seededRandom(42);
    for(let i=0;i<20;i++) assert.equal(a(),b());
});
test("world, signals and fixed step", () => {
    const world=k.createWorld(), id=k.createEntity(world);
    k.setComponent(world,id,"position",k.vec3(1,2,3));
    assert.deepEqual(k.queryEntities(world,"position"),[id]);
    k.destroyEntity(world,id);
    assert.equal(k.entityCount(world),0);
    const signal=k.createSignal(); let count=0;
    k.once(signal,()=>count++); k.emit(signal); k.emit(signal); assert.equal(count,1);
    const step=k.createFixedStep(.1); let ticks=0;
    k.advanceFixedStep(step,.25,()=>ticks++);
    assert.equal(ticks,2);
});
test("easing endpoints and clocks", () => {
    for(const name of Object.keys(k).filter(n=>n.startsWith("ease"))) {
        assert.ok(Math.abs(k[name](0))<1e-6,name);
        assert.ok(Math.abs(k[name](1)-1)<1e-6,name);
    }
    const c=k.createClock(); assert.equal(k.tickClock(c,1000),0);
    assert.equal(k.tickClock(c,1050),.05);
});
test("Wasm loader accepts a minimal module", async () => {
    const original=globalThis.fetch;
    globalThis.fetch=async()=>new Response(new Uint8Array([0,97,115,109,1,0,0,0]));
    try { assert.deepEqual(Object.keys(await k.loadWasm("example.wasm")),[]); }
    finally { globalThis.fetch=original; }
});

test("experimental hypercube geometry and projection",()=>{
    const cube=k.hyperCube(4), p=k.rotatePlane([1,0,0,0],0,3,Math.PI/2);
    assert.equal(cube.vertices.length,16);
    assert.equal(cube.edges.length,32);
    assert.equal(k.hyperCube(5).edges.length,80);
    assert.ok(Math.abs(p[3]-1)<1e-9);
    assert.deepEqual(k.spin4([1,2,3,4],[1,0,0,0],[1,0,0,0]),[1,2,3,4]);
    assert.deepEqual(k.projectHyper([1,2,3,0]),[1,2,3]);
    assert.equal(k.inHyperSlice([0,0,0,2],1,[0]),false);
});
test("game facade exposes the same module functions",()=>{
    assert.equal(k.pal.scene.createWorld,k.createWorld);
    assert.equal(k.pal.wasm.load,k.loadWasm);
});
