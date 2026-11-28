#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uTexture;
uniform vec3 uTint;
uniform float uEmissive;
uniform vec3 uViewPos;
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform int uLightCount;
uniform vec3 uLightPos[8];
uniform vec3 uLightColor[8];
uniform float uLightPower[8];

void main()
{
    vec3 base = texture(uTexture, vUV).rgb * uTint;
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uViewPos - vWorldPos);
    vec3 color = base * 0.20;

    for (int i = 0; i < 8; ++i)
    {
        if (i >= uLightCount) break;
        vec3 L = uLightPos[i] - vWorldPos;
        float d = length(L);
        L = L / max(d, 0.001);
        float diff = max(dot(N, L), 0.0);
        float att = 1.0 / (1.0 + 0.20 * d + 0.055 * d * d);
        vec3 H = normalize(L + V);
        float spec = pow(max(dot(N, H), 0.0), 24.0) * 0.10;
        color += base * (diff + spec) * uLightColor[i] * uLightPower[i] * att;
    }

    color += base * uEmissive;

    float dist = length(uViewPos - vWorldPos);
    float fog = 1.0 - exp(-uFogDensity * dist);
    fog = clamp(fog, 0.0, 0.82);
    color = mix(color, uFogColor, fog);

    FragColor = vec4(color, 1.0);
}

