// Pineapple-1x game API. Coordinates are in world units unless noted.
export function clamp(x, lo, hi) { return Math.max(lo, Math.min(hi, x)); }
export function lerp(a, b, t) { return a + (b - a) * t; }
export function inverseLerp(a, b, x) { return a === b ? 0 : (x - a) / (b - a); }
export function remap(x, a, b, c, d) { return lerp(c, d, inverseLerp(a, b, x)); }
export function saturate(x) { return clamp(x, 0, 1); }
export function smoothstep(a, b, x) { const t = saturate(inverseLerp(a,b,x)); return t*t*(3-2*t); }
export function smootherstep(a, b, x) { const t = saturate(inverseLerp(a,b,x)); return t*t*t*(t*(t*6-15)+10); }
export function degreesToRadians(x) { return x*Math.PI/180; }
export function radiansToDegrees(x) { return x*180/Math.PI; }
export function wrap(x, lo, hi) { const n=hi-lo; return n>0 ? ((x-lo)%n+n)%n+lo : lo; }
export function pingPong(x, length) { return length>0 ? length-Math.abs(wrap(x,0,2*length)-length) : 0; }
export function moveTowards(x, target, step) { return x+clamp(target-x,-Math.abs(step),Math.abs(step)); }
export function damp(x, target, rate, dt) { return lerp(x,target,1-Math.exp(-Math.max(0,rate*dt))); }
export function angleDelta(a, b) { return wrap(b-a+Math.PI,0,2*Math.PI)-Math.PI; }
export function angleLerp(a, b, t) { return a+angleDelta(a,b)*t; }
export function approximately(a, b, epsilon=1e-6) { return Math.abs(a-b)<=epsilon; }
export function isPowerOfTwo(n) { return Number.isSafeInteger(n) && n>0 && Number.isInteger(Math.log2(n)); }
export function nextPowerOfTwo(n) { return 2**Math.ceil(Math.log2(Math.max(1,n))); }
export function gcd(a, b) { a=Math.abs(Math.trunc(a)); b=Math.abs(Math.trunc(b)); while(b) [a,b]=[b,a%b]; return a; }
export function lcm(a, b) { return a&&b ? Math.abs(a*b)/gcd(a,b) : 0; }
export function fract(x) { return x-Math.floor(x); }
export function signNonzero(x) { return x<0 ? -1 : 1; }
export function hypot2(x, y) { return Math.hypot(x,y); }
export function hypot3(x, y, z) { return Math.hypot(x,y,z); }
export function roundTo(x, digits=0) { const k=10**digits; return Math.round(x*k)/k; }
export function quantize(x, step) { return step ? Math.round(x/step)*step : x; }
export function factorial(n) { if(!Number.isInteger(n)||n<0) return NaN; let r=1; for(let i=2;i<=n;i++) r*=i; return r; }
export function binomial(n, k) { if(k<0||k>n||!Number.isInteger(n)||!Number.isInteger(k)) return 0; let r=1; for(let i=1;i<=Math.min(k,n-k);i++) r=r*(n-i+1)/i; return Math.round(r); }
export function bezierQuadratic(a,b,c,t) { const u=1-t; return u*u*a+2*u*t*b+t*t*c; }
export function bezierCubic(a,b,c,d,t) { const u=1-t; return u*u*u*a+3*u*u*t*b+3*u*t*t*c+t*t*t*d; }
export function hermite(a,b,ta,tb,t) { const t2=t*t,t3=t2*t; return (2*t3-3*t2+1)*a+(t3-2*t2+t)*ta+(-2*t3+3*t2)*b+(t3-t2)*tb; }

// Vectors are plain {x,y} or {x,y,z} values. Operations return new values.
export function vec2(x=0,y=0) { return {x,y}; }
export function v2Add(a,b) { return vec2(a.x+b.x,a.y+b.y); }
export function v2Sub(a,b) { return vec2(a.x-b.x,a.y-b.y); }
export function v2Mul(a,b) { return vec2(a.x*b.x,a.y*b.y); }
export function v2Scale(a,s) { return vec2(a.x*s,a.y*s); }
export function v2Dot(a,b) { return a.x*b.x+a.y*b.y; }
export function v2Cross(a,b) { return a.x*b.y-a.y*b.x; }
export function v2Length(a) { return Math.hypot(a.x,a.y); }
export function v2LengthSq(a) { return a.x*a.x+a.y*a.y; }
export function v2Distance(a,b) { return Math.hypot(a.x-b.x,a.y-b.y); }
export function v2DistanceSq(a,b) { return (a.x-b.x)**2+(a.y-b.y)**2; }
export function v2Normalize(a) { const n=v2Length(a); return n ? v2Scale(a,1/n) : vec2(); }
export function v2Negate(a) { return vec2(-a.x,-a.y); }
export function v2Perpendicular(a) { return vec2(-a.y,a.x); }
export function v2Rotate(a,r) { const c=Math.cos(r),s=Math.sin(r); return vec2(a.x*c-a.y*s,a.x*s+a.y*c); }
export function v2Angle(a) { return Math.atan2(a.y,a.x); }
export function v2FromAngle(r, length=1) { return vec2(Math.cos(r)*length,Math.sin(r)*length); }
export function v2Lerp(a,b,t) { return vec2(lerp(a.x,b.x,t),lerp(a.y,b.y,t)); }
export function v2Reflect(a,n) { return v2Sub(a,v2Scale(n,2*v2Dot(a,n))); }
export function v2Clamp(a,lo,hi) { return vec2(clamp(a.x,lo.x,hi.x),clamp(a.y,lo.y,hi.y)); }
export function v2Limit(a,max) { const n=v2Length(a); return n>max && n ? v2Scale(a,Math.max(0,max)/n) : vec2(a.x,a.y); }
export function v2Project(a,b) { const d=v2LengthSq(b); return d ? v2Scale(b,v2Dot(a,b)/d) : vec2(); }
export function v2MoveTowards(a,b,step) { const d=v2Sub(b,a), n=v2Length(d); return n<=step || !n ? vec2(b.x,b.y) : v2Add(a,v2Scale(d,Math.max(0,step)/n)); }
export function v2Min(a,b) { return vec2(Math.min(a.x,b.x),Math.min(a.y,b.y)); }
export function v2Max(a,b) { return vec2(Math.max(a.x,b.x),Math.max(a.y,b.y)); }
export function v2Floor(a) { return vec2(Math.floor(a.x),Math.floor(a.y)); }
export function v2Round(a) { return vec2(Math.round(a.x),Math.round(a.y)); }

export function vec3(x=0,y=0,z=0) { return {x,y,z}; }
export function v3Add(a,b) { return vec3(a.x+b.x,a.y+b.y,a.z+b.z); }
export function v3Sub(a,b) { return vec3(a.x-b.x,a.y-b.y,a.z-b.z); }
export function v3Mul(a,b) { return vec3(a.x*b.x,a.y*b.y,a.z*b.z); }
export function v3Scale(a,s) { return vec3(a.x*s,a.y*s,a.z*s); }
export function v3Dot(a,b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
export function v3Cross(a,b) { return vec3(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x); }
export function v3Length(a) { return Math.hypot(a.x,a.y,a.z); }
export function v3LengthSq(a) { return v3Dot(a,a); }
export function v3Distance(a,b) { return v3Length(v3Sub(a,b)); }
export function v3Normalize(a) { const n=v3Length(a); return n ? v3Scale(a,1/n) : vec3(); }
export function v3Lerp(a,b,t) { return vec3(lerp(a.x,b.x,t),lerp(a.y,b.y,t),lerp(a.z,b.z,t)); }
export function v3Negate(a) { return v3Scale(a,-1); }
export function v3Reflect(a,n) { return v3Sub(a,v3Scale(n,2*v3Dot(a,n))); }
export function v3Project(a,b) { const d=v3LengthSq(b); return d ? v3Scale(b,v3Dot(a,b)/d) : vec3(); }
export function v3Min(a,b) { return vec3(Math.min(a.x,b.x),Math.min(a.y,b.y),Math.min(a.z,b.z)); }
export function v3Max(a,b) { return vec3(Math.max(a.x,b.x),Math.max(a.y,b.y),Math.max(a.z,b.z)); }
export function v3Clamp(a,lo,hi) { return vec3(clamp(a.x,lo.x,hi.x),clamp(a.y,lo.y,hi.y),clamp(a.z,lo.z,hi.z)); }
export function v3RotateX(a,r) { const c=Math.cos(r),s=Math.sin(r); return vec3(a.x,a.y*c-a.z*s,a.y*s+a.z*c); }
export function v3RotateY(a,r) { const c=Math.cos(r),s=Math.sin(r); return vec3(a.x*c+a.z*s,a.y,-a.x*s+a.z*c); }
export function v3RotateZ(a,r) { const c=Math.cos(r),s=Math.sin(r); return vec3(a.x*c-a.y*s,a.x*s+a.y*c,a.z); }
export function v3Angle(a,b) { const d=v3Length(a)*v3Length(b); return d ? Math.acos(clamp(v3Dot(a,b)/d,-1,1)) : 0; }
export function v3Limit(a,max) { const n=v3Length(a); return n>max && n ? v3Scale(a,Math.max(0,max)/n) : vec3(a.x,a.y,a.z); }
export function v3MoveTowards(a,b,step) { const d=v3Sub(b,a),n=v3Length(d); return n<=step||!n ? vec3(b.x,b.y,b.z) : v3Add(a,v3Scale(d,Math.max(0,step)/n)); }
export function v3FaceNormal(a,b,c) { return v3Normalize(v3Cross(v3Sub(b,a),v3Sub(c,a))); }
export function v3ToArray(a) { return [a.x,a.y,a.z]; }
export function v3FromArray(a) { return vec3(a[0]??0,a[1]??0,a[2]??0); }

// Rectangles use {x,y,w,h}; circles use {x,y,r}; boxes use {min,max}.
export function rect(x=0,y=0,w=0,h=0) { return {x,y,w,h}; }
export function rectCenter(r) { return vec2(r.x+r.w/2,r.y+r.h/2); }
export function rectArea(r) { return Math.max(0,r.w)*Math.max(0,r.h); }
export function rectTranslate(r,v) { return rect(r.x+v.x,r.y+v.y,r.w,r.h); }
export function rectExpand(r,n) { return rect(r.x-n,r.y-n,r.w+2*n,r.h+2*n); }
export function rectUnion(a,b) { const x=Math.min(a.x,b.x),y=Math.min(a.y,b.y); return rect(x,y,Math.max(a.x+a.w,b.x+b.w)-x,Math.max(a.y+a.h,b.y+b.h)-y); }
export function rectIntersection(a,b) { const x=Math.max(a.x,b.x),y=Math.max(a.y,b.y); return rect(x,y,Math.max(0,Math.min(a.x+a.w,b.x+b.w)-x),Math.max(0,Math.min(a.y+a.h,b.y+b.h)-y)); }
export function pointInRect(p,r) { return p.x>=r.x&&p.y>=r.y&&p.x<=r.x+r.w&&p.y<=r.y+r.h; }
export function rectOverlaps(a,b) { return a.x<b.x+b.w&&a.x+a.w>b.x&&a.y<b.y+b.h&&a.y+a.h>b.y; }
export function closestPointRect(p,r) { return vec2(clamp(p.x,r.x,r.x+r.w),clamp(p.y,r.y,r.y+r.h)); }
export function circle(x=0,y=0,r=0) { return {x,y,r}; }
export function circleArea(c) { return Math.PI*c.r*c.r; }
export function circleCircumference(c) { return 2*Math.PI*c.r; }
export function pointInCircle(p,c) { return v2DistanceSq(p,c)<=c.r*c.r; }
export function circlesOverlap(a,b) { return v2DistanceSq(a,b)<=(a.r+b.r)**2; }
export function circleRectOverlap(c,r) { return pointInCircle(closestPointRect(c,r),c); }
export function closestPointSegment(p,a,b) { const d=v2Sub(b,a),n=v2LengthSq(d); return v2Add(a,v2Scale(d,n?saturate(v2Dot(v2Sub(p,a),d)/n):0)); }
export function distanceToSegment(p,a,b) { return v2Distance(p,closestPointSegment(p,a,b)); }
export function segmentIntersection(a,b,c,d) {
    const r=v2Sub(b,a),s=v2Sub(d,c),den=v2Cross(r,s);
    if(Math.abs(den)<1e-9) return null;
    const t=v2Cross(v2Sub(c,a),s)/den,u=v2Cross(v2Sub(c,a),r)/den;
    return t>=0&&t<=1&&u>=0&&u<=1 ? v2Add(a,v2Scale(r,t)) : null;
}
export function triangleArea(a,b,c) { return Math.abs(v2Cross(v2Sub(b,a),v2Sub(c,a)))/2; }
export function pointInTriangle(p,a,b,c) {
    const area=triangleArea(a,b,c);
    return area>0&&approximately(area,triangleArea(p,a,b)+triangleArea(p,b,c)+triangleArea(p,c,a),1e-7);
}
export function polygonArea(points) {
    let a=0; for(let i=0;i<points.length;i++) a+=v2Cross(points[i],points[(i+1)%points.length]);
    return Math.abs(a)/2;
}
export function pointInPolygon(p,points) {
    let inside=false;
    for(let i=0,j=points.length-1;i<points.length;j=i++) {
        const a=points[i],b=points[j];
        if((a.y>p.y)!==(b.y>p.y)&&p.x<(b.x-a.x)*(p.y-a.y)/(b.y-a.y)+a.x) inside=!inside;
    }
    return inside;
}
export function box3(min,max) { return {min,max}; }
export function pointInBox(p,b) { return p.x>=b.min.x&&p.x<=b.max.x&&p.y>=b.min.y&&p.y<=b.max.y&&p.z>=b.min.z&&p.z<=b.max.z; }
export function boxesOverlap(a,b) { return a.min.x<=b.max.x&&a.max.x>=b.min.x&&a.min.y<=b.max.y&&a.max.y>=b.min.y&&a.min.z<=b.max.z&&a.max.z>=b.min.z; }
export function boxCenter(b) { return v3Scale(v3Add(b.min,b.max),.5); }
export function boxSize(b) { return v3Sub(b.max,b.min); }
export function boxVolume(b) { const s=boxSize(b); return Math.max(0,s.x)*Math.max(0,s.y)*Math.max(0,s.z); }
export function closestPointBox(p,b) { return v3Clamp(p,b.min,b.max); }
export function sphereVolume(r) { return 4*Math.PI*r**3/3; }
export function spheresOverlap(a,ra,b,rb) { return v3Distance(a,b)<=ra+rb; }
export function sphereBoxOverlap(p,r,b) { return v3Distance(p,closestPointBox(p,b))<=r; }
export function boundsFromPoints(points) {
    if(!points.length) return box3(vec3(),vec3());
    let min={...points[0]},max={...points[0]};
    for(const p of points) { min=v3Min(min,p); max=v3Max(max,p); }
    return box3(min,max);
}

// Colors use channels in [0,1] unless a function explicitly mentions bytes.
export function rgba(r=0,g=0,b=0,a=1) { return {r,g,b,a}; }
export function colorFromHex(hex) {
    const s=String(hex).replace(/^#/,"");
    if(!/^(?:[0-9a-f]{3}|[0-9a-f]{4}|[0-9a-f]{6}|[0-9a-f]{8})$/i.test(s)) throw new Error("Invalid hex color");
    const h=s.length<5 ? [...s].map(c=>c+c).join("") : s;
    return rgba(parseInt(h.slice(0,2),16)/255,parseInt(h.slice(2,4),16)/255,parseInt(h.slice(4,6),16)/255,h.length===8?parseInt(h.slice(6,8),16)/255:1);
}
export function colorToHex(c,alpha=false) {
    const bytes=[c.r,c.g,c.b]; if(alpha) bytes.push(c.a??1);
    return "#"+bytes.map(x=>Math.round(saturate(x)*255).toString(16).padStart(2,"0")).join("");
}
export function colorCss(c) { return "rgba("+[c.r,c.g,c.b].map(x=>Math.round(saturate(x)*255)).join(",")+","+saturate(c.a??1)+")"; }
export function colorLerp(a,b,t) { return rgba(lerp(a.r,b.r,t),lerp(a.g,b.g,t),lerp(a.b,b.b,t),lerp(a.a??1,b.a??1,t)); }
export function colorMultiply(a,b) { return rgba(a.r*b.r,a.g*b.g,a.b*b.b,(a.a??1)*(b.a??1)); }
export function colorAlpha(c,a) { return rgba(c.r,c.g,c.b,a); }
export function colorInvert(c) { return rgba(1-c.r,1-c.g,1-c.b,c.a??1); }
export function colorLuminance(c) { return .2126*c.r+.7152*c.g+.0722*c.b; }
export function colorGrayscale(c) { const l=colorLuminance(c); return rgba(l,l,l,c.a??1); }
export function srgbToLinear(x) { return x<=.04045 ? x/12.92 : ((x+.055)/1.055)**2.4; }
export function linearToSrgb(x) { return x<=.0031308 ? x*12.92 : 1.055*x**(1/2.4)-.055; }
export function colorToLinear(c) { return rgba(srgbToLinear(c.r),srgbToLinear(c.g),srgbToLinear(c.b),c.a??1); }
export function colorToSrgb(c) { return rgba(linearToSrgb(c.r),linearToSrgb(c.g),linearToSrgb(c.b),c.a??1); }
export function hsvToRgb(h,s,v,a=1) {
    h=wrap(h,0,1)*6; const i=Math.floor(h),f=h-i,p=v*(1-s),q=v*(1-f*s),t=v*(1-(1-f)*s);
    return [rgba(v,t,p,a),rgba(q,v,p,a),rgba(p,v,t,a),rgba(p,q,v,a),rgba(t,p,v,a),rgba(v,p,q,a)][i%6];
}
export function rgbToHsv(c) {
    const max=Math.max(c.r,c.g,c.b),min=Math.min(c.r,c.g,c.b),d=max-min;
    let h=0; if(d) h=max===c.r?wrap((c.g-c.b)/d,0,6):max===c.g?(c.b-c.r)/d+2:(c.r-c.g)/d+4;
    return {h:h/6,s:max?d/max:0,v:max,a:c.a??1};
}

// Easing functions accept normalized time; back/elastic may overshoot.
export function easeLinear(t) { return t; }
export function easeInQuad(t) { return t*t; }
export function easeOutQuad(t) { return 1-(1-t)**2; }
export function easeInOutQuad(t) { return t<.5 ? 2*t*t : 1-(-2*t+2)**2/2; }
export function easeInCubic(t) { return t**3; }
export function easeOutCubic(t) { return 1-(1-t)**3; }
export function easeInOutCubic(t) { return t<.5 ? 4*t**3 : 1-(-2*t+2)**3/2; }
export function easeInQuart(t) { return t**4; }
export function easeOutQuart(t) { return 1-(1-t)**4; }
export function easeInOutQuart(t) { return t<.5 ? 8*t**4 : 1-(-2*t+2)**4/2; }
export function easeInQuint(t) { return t**5; }
export function easeOutQuint(t) { return 1-(1-t)**5; }
export function easeInOutQuint(t) { return t<.5 ? 16*t**5 : 1-(-2*t+2)**5/2; }
export function easeInSine(t) { return 1-Math.cos(t*Math.PI/2); }
export function easeOutSine(t) { return Math.sin(t*Math.PI/2); }
export function easeInOutSine(t) { return -(Math.cos(Math.PI*t)-1)/2; }
export function easeInExpo(t) { return t===0 ? 0 : 2**(10*t-10); }
export function easeOutExpo(t) { return t===1 ? 1 : 1-2**(-10*t); }
export function easeInCirc(t) { return 1-Math.sqrt(Math.max(0,1-t*t)); }
export function easeOutCirc(t) { return Math.sqrt(Math.max(0,1-(t-1)**2)); }
export function easeInBack(t) { const c=1.70158; return (c+1)*t**3-c*t*t; }
export function easeOutBack(t) { return 1-easeInBack(1-t); }
export function easeOutBounce(t) {
    const n=7.5625,d=2.75;
    if(t<1/d) return n*t*t;
    if(t<2/d) return n*(t-=1.5/d)*t+.75;
    if(t<2.5/d) return n*(t-=2.25/d)*t+.9375;
    return n*(t-=2.625/d)*t+.984375;
}
export function easeInBounce(t) { return 1-easeOutBounce(1-t); }
export function easeOutElastic(t) { return t===0||t===1 ? t : 2**(-10*t)*Math.sin((t*10-.75)*2*Math.PI/3)+1; }

// Seeded random functions accept an optional generator returning [0,1).
export function seededRandom(seed) {
    let state=seed>>>0;
    return () => { state=(Math.imul(state,1664525)+1013904223)>>>0; return state/4294967296; };
}
export function randomRange(lo,hi,rng=Math.random) { return lo+(hi-lo)*rng(); }
export function randomInt(lo,hi,rng=Math.random) { return Math.floor(randomRange(Math.ceil(lo),Math.floor(hi)+1,rng)); }
export function randomSign(rng=Math.random) { return rng()<.5 ? -1 : 1; }
export function randomChoice(a,rng=Math.random) { return a.length ? a[Math.floor(rng()*a.length)] : undefined; }
export function shuffle(a,rng=Math.random) {
    const b=[...a]; for(let i=b.length-1;i>0;i--) { const j=Math.floor(rng()*(i+1)); [b[i],b[j]]=[b[j],b[i]]; } return b;
}
export function randomUnit2(rng=Math.random) { return v2FromAngle(rng()*2*Math.PI); }
export function randomInCircle(radius=1,rng=Math.random) { return v2Scale(randomUnit2(rng),Math.sqrt(rng())*radius); }
export function randomUnit3(rng=Math.random) {
    const z=randomRange(-1,1,rng),a=rng()*2*Math.PI,r=Math.sqrt(1-z*z);
    return vec3(r*Math.cos(a),r*Math.sin(a),z);
}
export function randomInSphere(radius=1,rng=Math.random) { return v3Scale(randomUnit3(rng),Math.cbrt(rng())*radius); }

// Collection helpers return new arrays unless their name says otherwise.
export function range(start,end,step=1) {
    if(!step) return []; const n=Math.max(0,Math.ceil((end-start)/step));
    return Array.from({length:n},(_,i)=>start+i*step);
}
export function last(a) { return a[a.length-1]; }
export function first(a) { return a[0]; }
export function atWrapped(a,i) { return a.length ? a[wrap(i,0,a.length)] : undefined; }
export function unique(a) { return [...new Set(a)]; }
export function chunk(a,n) { if(n<1) return []; const out=[]; for(let i=0;i<a.length;i+=n) out.push(a.slice(i,i+n)); return out; }
export function zip(a,b) { return a.slice(0,Math.min(a.length,b.length)).map((v,i)=>[v,b[i]]); }
export function enumerate(a) { return a.map((v,i)=>[i,v]); }
export function sum(a) { return a.reduce((x,y)=>x+y,0); }
export function average(a) { return a.length ? sum(a)/a.length : 0; }
export function minValue(a) { return a.length ? a.reduce((x,y)=>Math.min(x,y),Infinity) : undefined; }
export function maxValue(a) { return a.length ? a.reduce((x,y)=>Math.max(x,y),-Infinity) : undefined; }
export function countWhere(a,p) { let n=0; for(const v of a) if(p(v)) n++; return n; }
export function groupBy(a,key) { const out=new Map(); for(const v of a) { const k=key(v); if(!out.has(k)) out.set(k,[]); out.get(k).push(v); } return out; }
export function sortBy(a,key) { return [...a].sort((x,y)=>key(x)<key(y)?-1:key(x)>key(y)?1:0); }
export function removeAt(a,i) { return [...a.slice(0,i),...a.slice(i+1)]; }
export function insertAt(a,i,v) { return [...a.slice(0,i),v,...a.slice(i)]; }
export function rotateArray(a,n) { if(!a.length) return []; n=wrap(Math.trunc(n),0,a.length); return [...a.slice(n),...a.slice(0,n)]; }
export function partition(a,p) { const yes=[],no=[]; for(const v of a) (p(v)?yes:no).push(v); return [yes,no]; }
export function compact(a) { return a.filter(v=>v!==null&&v!==undefined); }
export function repeat(n,fn) { return Array.from({length:Math.max(0,Math.floor(n))},(_,i)=>fn(i)); }

// Canvas 2D drawing helpers preserve the caller's drawing state.
export function drawLine(ctx,a,b,color="#fff",width=1) {
    ctx.save(); ctx.strokeStyle=color; ctx.lineWidth=width; ctx.beginPath();
    ctx.moveTo(a.x,a.y); ctx.lineTo(b.x,b.y); ctx.stroke(); ctx.restore();
}
export function fillRect(ctx,r,color) { ctx.save(); ctx.fillStyle=color; ctx.fillRect(r.x,r.y,r.w,r.h); ctx.restore(); }
export function strokeRect(ctx,r,color,width=1) { ctx.save(); ctx.strokeStyle=color; ctx.lineWidth=width; ctx.strokeRect(r.x,r.y,r.w,r.h); ctx.restore(); }
export function fillCircle(ctx,c,color) { ctx.save(); ctx.fillStyle=color; ctx.beginPath(); ctx.arc(c.x,c.y,c.r,0,Math.PI*2); ctx.fill(); ctx.restore(); }
export function strokeCircle(ctx,c,color,width=1) { ctx.save(); ctx.strokeStyle=color; ctx.lineWidth=width; ctx.beginPath(); ctx.arc(c.x,c.y,c.r,0,Math.PI*2); ctx.stroke(); ctx.restore(); }
export function fillPolygon(ctx,points,color) {
    if(!points.length) return; ctx.save(); ctx.fillStyle=color; ctx.beginPath(); ctx.moveTo(points[0].x,points[0].y);
    for(const p of points.slice(1)) ctx.lineTo(p.x,p.y); ctx.closePath(); ctx.fill(); ctx.restore();
}
export function drawText(ctx,text,p,color="#fff",font="16px sans-serif") { ctx.save(); ctx.fillStyle=color; ctx.font=font; ctx.fillText(text,p.x,p.y); ctx.restore(); }
export function clearCanvas(ctx) { ctx.clearRect(0,0,ctx.canvas.width,ctx.canvas.height); }
export function clearColor(ctx,color) { fillRect(ctx,rect(0,0,ctx.canvas.width,ctx.canvas.height),color); }
export function drawSprite(ctx,image,source,dest) { ctx.drawImage(image,source.x,source.y,source.w,source.h,dest.x,dest.y,dest.w,dest.h); }
export function drawGrid(ctx,cell,color="#444") {
    if(cell<=0) return; const w=ctx.canvas.width,h=ctx.canvas.height;
    for(let x=0;x<=w;x+=cell) drawLine(ctx,vec2(x,0),vec2(x,h),color);
    for(let y=0;y<=h;y+=cell) drawLine(ctx,vec2(0,y),vec2(w,y),color);
}
export function screenToWorld(p,camera) { return v2Add(v2Scale(v2Sub(p,camera.offset),1/camera.zoom),camera.position); }
export function worldToScreen(p,camera) { return v2Add(v2Scale(v2Sub(p,camera.position),camera.zoom),camera.offset); }
export function canvasPointer(canvas,event) {
    const r=canvas.getBoundingClientRect();
    return vec2((event.clientX-r.left)*canvas.width/r.width,(event.clientY-r.top)*canvas.height/r.height);
}

// Time is measured in seconds. Call tickClock once per animation frame.
export function createClock(maxDelta=.1) { return {last:null,elapsed:0,delta:0,maxDelta}; }
export function tickClock(clock,nowMs) {
    const d=clock.last===null ? 0 : clamp((nowMs-clock.last)/1000,0,clock.maxDelta);
    clock.last=nowMs; clock.delta=d; clock.elapsed+=d; return d;
}
export function resetClock(clock) { clock.last=null; clock.elapsed=0; clock.delta=0; }
export function createFixedStep(step=1/60,maxSteps=8) { return {step,maxSteps,accumulator:0}; }
export function advanceFixedStep(state,delta,update) {
    if(state.step<=0) return 0;
    state.accumulator+=Math.max(0,delta); let n=0;
    while(state.accumulator>=state.step && n<state.maxSteps) { update(state.step); state.accumulator-=state.step; n++; }
    if(n===state.maxSteps) state.accumulator=Math.min(state.accumulator,state.step);
    return state.accumulator/state.step;
}
export function startTimer(seconds) { return {remaining:Math.max(0,seconds),duration:Math.max(0,seconds)}; }
export function updateTimer(timer,dt) { timer.remaining=Math.max(0,timer.remaining-Math.max(0,dt)); return timer.remaining===0; }
export function timerProgress(timer) { return timer.duration ? 1-timer.remaining/timer.duration : 1; }
export function resetTimer(timer) { timer.remaining=timer.duration; }

// Signals return an unsubscribe function. Emission uses a snapshot.
export function createSignal() { return new Set(); }
export function subscribe(signal,fn) { signal.add(fn); return () => signal.delete(fn); }
export function emit(signal,...args) { for(const fn of [...signal]) fn(...args); }
export function clearSignal(signal) { signal.clear(); }
export function once(signal,fn) { const off=subscribe(signal,(...args)=>{off();fn(...args);}); return off; }

// Minimal entity/component storage. Component names are strings.
export function createWorld() { return {nextId:1,entities:new Set(),components:new Map()}; }
export function createEntity(world) { const id=world.nextId++; world.entities.add(id); return id; }
export function hasEntity(world,id) { return world.entities.has(id); }
export function destroyEntity(world,id) { world.entities.delete(id); for(const store of world.components.values()) store.delete(id); }
export function setComponent(world,id,name,value) {
    if(!hasEntity(world,id)) throw new Error("Unknown entity");
    if(!world.components.has(name)) world.components.set(name,new Map());
    world.components.get(name).set(id,value); return value;
}
export function getComponent(world,id,name) { return world.components.get(name)?.get(id); }
export function hasComponent(world,id,name) { return world.components.get(name)?.has(id)??false; }
export function removeComponent(world,id,name) { return world.components.get(name)?.delete(id)??false; }
export function queryEntities(world,...names) { return [...world.entities].filter(id=>names.every(n=>hasComponent(world,id,n))); }
export function clearWorld(world) { world.entities.clear(); world.components.clear(); }
export function entityCount(world) { return world.entities.size; }

// Browser input tracks transitions until endInputFrame is called.
export function createInput(target=window) {
    const input={keys:new Set(),pressed:new Set(),released:new Set(),buttons:new Set(),
        pointer:vec2(),wheel:0,dispose:null};
    const down=e=>{if(!input.keys.has(e.code)) input.pressed.add(e.code); input.keys.add(e.code);};
    const up=e=>{input.keys.delete(e.code);input.released.add(e.code);};
    const move=e=>{input.pointer=vec2(e.clientX,e.clientY);};
    const pd=e=>input.buttons.add(e.button),pu=e=>input.buttons.delete(e.button);
    const wheel=e=>{input.wheel+=e.deltaY;};
    const blur=()=>{for(const k of input.keys) input.released.add(k);input.keys.clear();input.buttons.clear();};
    const handlers={keydown:down,keyup:up,pointermove:move,pointerdown:pd,pointerup:pu,wheel,blur};
    for(const [name,fn] of Object.entries(handlers)) target.addEventListener(name,fn);
    input.dispose=()=>{for(const [name,fn] of Object.entries(handlers)) target.removeEventListener(name,fn);};
    return input;
}
export function keyDown(input,code) { return input.keys.has(code); }
export function keyPressed(input,code) { return input.pressed.has(code); }
export function keyReleased(input,code) { return input.released.has(code); }
export function pointerButton(input,button=0) { return input.buttons.has(button); }
export function endInputFrame(input) { input.pressed.clear(); input.released.clear(); input.wheel=0; }
export function disposeInput(input) { input.dispose?.(); }

// Kinematics and steering for simple arcade simulations.
export function integrateVelocity(position,velocity,dt) { return v3Add(position,v3Scale(velocity,dt)); }
export function integrateAcceleration(velocity,acceleration,dt) { return v3Add(velocity,v3Scale(acceleration,dt)); }
export function gravityVelocity(velocity,gravity,dt) { return v3Add(velocity,v3Scale(gravity,dt)); }
export function dragVelocity(velocity,drag,dt) { return v3Scale(velocity,Math.exp(-Math.max(0,drag)*dt)); }
export function seekVelocity(position,target,speed) { return v3Scale(v3Normalize(v3Sub(target,position)),speed); }
export function arrivalVelocity(position,target,speed,radius) {
    const d=v3Sub(target,position),n=v3Length(d);
    return n ? v3Scale(d,speed*Math.min(1,n/Math.max(radius,1e-9))/n) : vec3();
}
export function velocityToForce(current,desired,maxForce) { return v3Limit(v3Sub(desired,current),maxForce); }
export function ballisticPosition(p,v,g,t) { return v3Add(v3Add(p,v3Scale(v,t)),v3Scale(g,.5*t*t)); }
export function impulseVelocity(v,impulse,mass) { return mass>0 ? v3Add(v,v3Scale(impulse,1/mass)) : v3FromArray(v3ToArray(v)); }
export function bounceVelocity(v,normal,restitution=1) {
    const n=v3Normalize(normal),d=v3Dot(v,n);
    return d<0 ? v3Sub(v,v3Scale(n,(1+restitution)*d)) : v3FromArray(v3ToArray(v));
}

// Asset loading helpers. Failures reject so callers can show an error.
export async function loadImage(url) {
    const response=await fetch(url);
    if(!response.ok) throw new Error("Image HTTP "+response.status);
    return createImageBitmap(await response.blob());
}
export async function loadJson(url) {
    const response=await fetch(url); if(!response.ok) throw new Error("JSON HTTP "+response.status);
    return response.json();
}
export async function loadText(url) {
    const response=await fetch(url); if(!response.ok) throw new Error("Text HTTP "+response.status);
    return response.text();
}
export async function loadWasm(url,imports={}) {
    const response=await fetch(url); if(!response.ok) throw new Error("Wasm HTTP "+response.status);
    return (await WebAssembly.instantiate(await response.arrayBuffer(),imports)).instance.exports;
}
export function createAssetCache() { return new Map(); }
export function cachedAsset(cache,key,loader) {
    if(!cache.has(key)) {
        const pending=Promise.resolve().then(()=>loader(key)).catch(e=>{cache.delete(key);throw e;});
        cache.set(key,pending);
    }
    return cache.get(key);
}
export function clearAssetCache(cache) { cache.clear(); }

// Experimental higher-dimensional geometry. Coordinates are plain number arrays.
export function hyperCube(dim=4) {
    if(!Number.isInteger(dim) || dim<2 || dim>5) throw RangeError("Dimension must be 2..5");
    const vertices=Array.from({length:1<<dim},(_,i)=>Array.from({length:dim},(_,k)=>(i>>k)&1?1:-1));
    const edges=[];
    for(let i=0;i<vertices.length;i++) for(let k=0;k<dim;k++)
        if(!((i>>k)&1)) edges.push([i,i|(1<<k)]);
    return {dimension:dim,vertices,edges,experimental:dim>3};
}
export function rotatePlane(point,axisA,axisB,angle) {
    if(axisA===axisB || axisA<0 || axisB<0 || axisA>=point.length || axisB>=point.length)
        throw RangeError("Invalid rotation plane");
    const out=point.slice(), c=Math.cos(angle), s=Math.sin(angle);
    out[axisA]=point[axisA]*c-point[axisB]*s;
    out[axisB]=point[axisA]*s+point[axisB]*c;
    return out;
}
function hyperQuat(a,b) {
    const [w,x,y,z]=a, [v,i,j,k]=b;
    return [w*v-x*i-y*j-z*k,w*i+x*v+y*k-z*j,w*j-x*k+y*v+z*i,w*k+x*j-y*i+z*v];
}
export function spin4(point,left,right) {
    const unit=q=>{const n=Math.hypot(...q); if(!n) throw RangeError("Zero quaternion"); return q.map(x=>x/n);};
    const l=unit(left), r=unit(right), p=[point[3],point[0],point[1],point[2]];
    const q=hyperQuat(hyperQuat(l,p),[r[0],-r[1],-r[2],-r[3]]);
    return [q[1],q[2],q[3],q[0]];
}
export function projectHyper(point,distances=[4,4]) {
    let p=point.slice(), i=0;
    while(p.length>3) {
        const distance=distances[i++]??4, denominator=distance-p[p.length-1];
        if(Math.abs(denominator)<1e-6) return null;
        const scale=distance/denominator;
        p=p.slice(0,-1).map(x=>x*scale);
    }
    return p;
}
export function inHyperSlice(position,radius,slices) {
    return slices.every((value,i)=>Math.abs((position[3+i]??Infinity)-value)<=radius);
}
export function createHyperSpace(dimension=4) {
    if(![2,3,4,5].includes(dimension)) throw RangeError("Dimension must be 2..5");
    return {dimension,experimental:dimension>3,bodies:[],slice:Array(Math.max(0,dimension-3)).fill(0)};
}

// Named entry point for the most frequently used game modules.
export const pal=Object.freeze({
    scene:Object.freeze({createWorld,createEntity,hasEntity,destroyEntity,setComponent,getComponent,
        hasComponent,removeComponent,queryEntities,clearWorld,entityCount,createHyperSpace}),
    assets:Object.freeze({loadImage,loadJson,loadText,createAssetCache,cachedAsset,clearAssetCache}),
    input:Object.freeze({createInput,keyDown,keyPressed,keyReleased,pointerButton,endInputFrame,disposeInput}),
    phys:Object.freeze({integrateVelocity,integrateAcceleration,gravityVelocity,dragVelocity,
        seekVelocity,arrivalVelocity,impulseVelocity,bounceVelocity,createFixedStep,advanceFixedStep}),
    wasm:Object.freeze({load:loadWasm}),
    debug:Object.freeze({log:(...args)=>console.log(...args),warn:(...args)=>console.warn(...args)}),
    draw:Object.freeze({drawLine,fillRect,strokeRect,fillCircle,strokeCircle,fillPolygon,drawText,drawSprite,drawGrid})
});
