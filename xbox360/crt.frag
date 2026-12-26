#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_screen;

float rounded_box(vec2 p, vec2 half_size, float radius)
{
    vec2 q = abs(p) - half_size + vec2(radius);
    return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - radius;
}

void main()
{
    vec2 uv = v_uv;
    vec2 pixel = gl_FragCoord.xy;

    vec3 background = mix(vec3(0.012, 0.020, 0.035),
                          vec3(0.025, 0.060, 0.075), uv.y);
    float grid_x = 1.0 - smoothstep(0.0, 0.012, abs(fract(uv.x * 36.0) - 0.5));
    float grid_y = 1.0 - smoothstep(0.0, 0.012, abs(fract(uv.y * 20.0) - 0.5));
    background += vec3(0.008, 0.025, 0.030) * grid_x * grid_y;

    float shell = 1.0 - smoothstep(0.0, 0.0035,
        rounded_box(uv - vec2(0.455, 0.505), vec2(0.335, 0.365), 0.025));
    float display = 1.0 - smoothstep(0.0, 0.003,
        rounded_box(uv - vec2(0.455, 0.505), vec2(0.302, 0.295), 0.014));

    vec3 shell_color = mix(vec3(0.030, 0.055, 0.078),
                           vec3(0.075, 0.115, 0.140),
                           1.0 - smoothstep(0.0, 0.75, uv.y));
    vec3 screen_color = mix(vec3(0.008, 0.026, 0.033),
                            vec3(0.012, 0.070, 0.073), uv.y);
    vec2 screen_min = vec2(0.455 - 0.302, 0.505 - 0.295);
    vec2 screen_uv = clamp((uv - screen_min) / vec2(0.604, 0.590),
                           vec2(0.0), vec2(1.0));
    vec3 emulated = texture(u_screen, vec2(screen_uv.x, 1.0 - screen_uv.y)).rgb;
    float scanline = 0.78 + 0.22 * step(1.0, mod(pixel.y, 3.0));
    float phosphor = 0.94 + 0.06 * step(0.5, fract(pixel.x / 3.0));
    float center_glow = 1.0 - smoothstep(0.0, 0.55,
        length((uv - vec2(0.455, 0.51)) * vec2(1.0, 1.65)));
    float horizontal_beam = 1.0 - smoothstep(0.0, 0.012, abs(uv.y - 0.51));
    vec3 crt_signal = emulated * vec3(1.03, 1.02, 0.96) * scanline * phosphor;
    screen_color = mix(screen_color, crt_signal, 0.96);
    screen_color += vec3(0.015, 0.055, 0.050) * center_glow;
    screen_color += vec3(0.025, 0.12, 0.10) * horizontal_beam;

    vec3 result = mix(background, shell_color, shell);
    result = mix(result, screen_color * scanline * phosphor, display);

    float glow = 1.0 - smoothstep(0.0, 0.025,
        abs(rounded_box(uv - vec2(0.455, 0.505), vec2(0.307, 0.300), 0.016)));
    result += vec3(0.012, 0.095, 0.085) * glow * (1.0 - display);

    float card_a = step(0.775, uv.x) * step(uv.x, 0.96) * step(uv.y, 0.80) * step(0.62, uv.y);
    float card_b = step(0.775, uv.x) * step(uv.x, 0.96) * step(uv.y, 0.56) * step(0.38, uv.y);
    float card_c = step(0.775, uv.x) * step(uv.x, 0.96) * step(uv.y, 0.32) * step(0.12, uv.y);
    float cards = max(card_a, max(card_b, card_c));
    result = mix(result, vec3(0.025, 0.055, 0.080), cards * 0.94);

    float border_x = step(0.775, uv.x) * step(uv.x, 0.96);
    float border_y = step(0.12, uv.y) * step(uv.y, 0.80);
    float card_lines = border_x * border_y *
        max(1.0 - smoothstep(0.0, 0.003, abs(fract(uv.y * 4.2) - 0.01)), 0.0);
    result += vec3(0.02, 0.10, 0.11) * card_lines * 0.55;

    float footer = step(0.045, uv.x) * step(uv.x, 0.96) *
                   step(uv.y, 0.085) * step(0.045, uv.y);
    result = mix(result, vec3(0.025, 0.050, 0.075), footer * 0.96);
    result += vec3(0.02, 0.13, 0.14) * footer *
              (1.0 - smoothstep(0.0, 0.002, abs(uv.y - 0.085)));

    float vignette = 1.0 - 0.22 * smoothstep(0.25, 0.85,
        length((uv - 0.5) * vec2(1.0, 0.85)));
    result *= vignette;
    o_color = vec4(result, 1.0);
}
