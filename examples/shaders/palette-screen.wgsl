struct Uniforms {
    resolution: vec2<f32>,
    time: f32,
};
@group(0) @binding(0) var<uniform> u: Uniforms;
struct VertexOutput { @builtin(position) position: vec4<f32>, };

@vertex
fn vs_main(@builtin(vertex_index) index: u32) -> VertexOutput {
    let p = array<vec2<f32>, 3>(vec2<f32>(-1.0,-1.0),vec2<f32>(3.0,-1.0),vec2<f32>(-1.0,3.0));
    var result: VertexOutput;
    result.position = vec4<f32>(p[index],0.0,1.0);
    return result;
}
fn palette(t: f32) -> vec3<f32> {
    return vec3<f32>(0.5) + vec3<f32>(0.5) * cos(6.28318 * (vec3<f32>(t) + vec3<f32>(0.263,0.416,0.557)));
}
@fragment
fn fs_main(input: VertexOutput) -> @location(0) vec4<f32> {
    let uv0 = (input.position.xy * 2.0 - u.resolution) / max(u.resolution.y, 1.0);
    var uv = uv0;
    var color = vec3<f32>(0.0);
    for (var i = 0.0; i < 4.0; i += 1.0) {
        uv = fract(uv * 1.5) - 0.5;
        var d = length(uv) * exp(-length(uv0));
        let col = palette(length(uv0) + i * 0.4 + u.time * 0.4);
        d = abs(sin(d * 8.0 + u.time) / 8.0);
        color += col * pow(0.01 / max(d, 0.0001), 1.2);
    }
    return vec4<f32>(color, 1.0);
}
