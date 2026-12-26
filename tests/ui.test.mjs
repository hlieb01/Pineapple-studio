import test from 'node:test';
import assert from 'node:assert/strict';
import { uiRect, hitTestUi } from '../src/runtime/pineapple-ui.js';

test('anchored UI rectangles and topmost hit testing',()=>{
  const a={type:'panel',anchor:'top-left',x:0,y:0,width:1280,height:720};
  const b={type:'button',anchor:'bottom-right',x:-200,y:-90,width:200,height:90};
  assert.deepEqual(uiRect(b,1280,720),{x:1080,y:630,width:200,height:90});
  assert.equal(hitTestUi({elements:[a,b]},1100,650,1280,720),b);
  assert.equal(hitTestUi({elements:[a,b]},1300,650,1280,720),null);
});
