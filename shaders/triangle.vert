#version 450

layout(location = 0) out vec3 color;

const vec2 positions[3] = vec2[3](
    vec2( 0.0,  0.6),
    vec2(-0.6, -0.5),
    vec2( 0.6, -0.5)
);

const vec3 colors[3] = vec3[3](
        vec3(1.0, 0.15, 0.20),
        vec3(0.15, 1.0, 0.35),
        vec3(0.20, 0.35, 1.0)
    );

layout(std140, set = 0, binding = 0) uniform MatrixBlock {
    mat4 View;
    mat4 Projection;
} matrices;

void main() {
    vec4 position = vec4(positions[gl_VertexIndex], 0.0, 1.0);
    gl_Position = matrices.Projection * matrices.View * position;
    color = colors[gl_VertexIndex];
}
