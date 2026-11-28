#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "Shader.h"
#include "Camera.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <direct.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

// ---------------- 基础参数 ----------------
const int N = 9;
const float CELL = 4.6f;
const float CEIL = 4.4f;
const float EYE = 1.65f;
const float PI = 3.1415926535f;

bool openH[N][N] = {};
bool openV[N][N] = {};
bool lightCell[N][N] = {};

std::mt19937 rng;

struct Light
{
    glm::vec3 pos;
    glm::vec3 color;
    float power;
};
std::vector<Light> lights;

struct Vertex
{
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
};

struct Mesh
{
    GLuint vao = 0;
    GLuint vbo = 0;
    GLsizei count = 0;
    GLuint texture = 0;
    glm::vec3 tint = glm::vec3(1.0f);
    float emissive = 0.0f;
};

struct OverlayVertex
{
    float x, y;
    glm::vec3 color;
};

// ---------------- 地形高度 ----------------
float terrainHeight(float x, float z)
{
    float h = 0.55f * std::sin(x * 0.18f) * std::cos(z * 0.15f);
    h += 0.28f * std::sin((x + z) * 0.11f);
    h += 0.45f * std::tanh((x - 18.0f) / 9.0f);
    return h;
}

glm::vec3 terrainNormal(float x, float z)
{
    const float e = 0.06f;
    float nx = terrainHeight(x - e, z) - terrainHeight(x + e, z);
    float nz = terrainHeight(x, z - e) - terrainHeight(x, z + e);
    return glm::normalize(glm::vec3(nx, 2.0f * e, nz));
}

// ---------------- 迷宫生成 ----------------
void generateMaze()
{
    std::memset(openH, 0, sizeof(openH));
    std::memset(openV, 0, sizeof(openV));
    std::memset(lightCell, 0, sizeof(lightCell));

    std::vector<std::vector<bool>> visited(N, std::vector<bool>(N, false));
    std::vector<std::pair<int, int>> stack;
    int sr = 0, sc = 0;
    visited[sr][sc] = true;
    stack.push_back({sr, sc});

    const int dr[4] = {1, -1, 0, 0};
    const int dc[4] = {0, 0, 1, -1};

    while (!stack.empty())
    {
        int r = stack.back().first;
        int c = stack.back().second;
        std::vector<int> dirs = {0, 1, 2, 3};
        std::shuffle(dirs.begin(), dirs.end(), rng);

        bool moved = false;
        for (int d : dirs)
        {
            int nr = r + dr[d];
            int nc = c + dc[d];
            if (nr < 0 || nc < 0 || nr >= N || nc >= N || visited[nr][nc]) continue;
            if (nr == r && nc == c + 1) openH[r][c] = true;
            if (nr == r && nc == c - 1) openH[r][nc] = true;
            if (nr == r + 1 && nc == c) openV[r][c] = true;
            if (nr == r - 1 && nc == c) openV[nr][c] = true;
            visited[nr][nc] = true;
            stack.push_back({nr, nc});
            moved = true;
            break;
        }
        if (!moved) stack.pop_back();
    }

    // 额外开口，制造环路和分支
    for (int r = 0; r < N; ++r)
    {
        for (int c = 0; c < N; ++c)
        {
            if (c + 1 < N && (rng() % 100) < 13) openH[r][c] = true;
            if (r + 1 < N && (rng() % 100) < 13) openV[r][c] = true;
        }
    }

    // 选择 6 个灯光位置，起点一定有灯
    std::vector<std::pair<int, int>> chosen;
    chosen.push_back({sr, sc});
    while (chosen.size() < 6)
    {
        int r = (int)(rng() % N);
        int c = (int)(rng() % N);
        bool dup = false;
        for (auto& p : chosen) if (p.first == r && p.second == c) dup = true;
        if (!dup) chosen.push_back({r, c});
    }

    lights.clear();
    for (size_t i = 0; i < chosen.size(); ++i)
    {
        int r = chosen[i].first;
        int c = chosen[i].second;
        lightCell[r][c] = true;
        Light L;
        L.pos = glm::vec3((c + 0.5f) * CELL, CEIL - 0.10f, (r + 0.5f) * CELL);
        if (i % 3 == 0) L.color = glm::vec3(0.72f, 0.86f, 1.0f);
        else L.color = glm::vec3(1.0f, 0.92f, 0.72f);
        L.power = (i == 0) ? 3.8f : 4.8f;
        lights.push_back(L);
    }

    std::cout << "Maze generated, seed = " << rng() << ", lights = " << lights.size() << std::endl;
}

// ---------------- 几何构造 ----------------
void addQuad(std::vector<Vertex>& out,
             const glm::vec3& a, const glm::vec3& b,
             const glm::vec3& c, const glm::vec3& d,
             const glm::vec3& n,
             const glm::vec2& ua, const glm::vec2& ub,
             const glm::vec2& uc, const glm::vec2& ud)
{
    out.push_back({a, n, ua});
    out.push_back({b, n, ub});
    out.push_back({c, n, uc});
    out.push_back({a, n, ua});
    out.push_back({c, n, uc});
    out.push_back({d, n, ud});
}

void addWall(std::vector<Vertex>& out,
             float x0, float z0, float x1, float z1,
             const glm::vec3& normal)
{
    float h0 = terrainHeight(x0, z0);
    float h1 = terrainHeight(x1, z1);
    glm::vec3 a(x0, h0, z0);
    glm::vec3 b(x1, h1, z1);
    glm::vec3 c(x1, CEIL, z1);
    glm::vec3 d(x0, CEIL, z0);
    float len = std::sqrt((x1 - x0) * (x1 - x0) + (z1 - z0) * (z1 - z0));
    addQuad(out, a, b, c, d, normal,
            glm::vec2(0.0f, 0.0f),
            glm::vec2(len * 0.24f, 0.0f),
            glm::vec2(len * 0.24f, 1.55f),
            glm::vec2(0.0f, 1.55f));
}

// ---------------- 程序化纹理 ----------------
unsigned int hashU(unsigned int x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

float hashNoise(int x, int y, int seed)
{
    unsigned int h = hashU((unsigned int)x * 374761393U +
                           (unsigned int)y * 668265263U +
                           (unsigned int)seed * 1442695041U);
    return (h & 0xffff) / 65535.0f;
}

GLuint makeTexture(int type)
{
    const int S = 128;
    std::vector<unsigned char> data(S * S * 4);

    for (int y = 0; y < S; ++y)
    {
        for (int x = 0; x < S; ++x)
        {
            float n = 0.55f * hashNoise(x / 2, y / 2, type + 11) +
                      0.45f * hashNoise(x, y, type + 37);
            float r = 1.0f, g = 1.0f, b = 1.0f;

            if (type == 0) // 墙纸：潮湿、发黄的旧墙
            {
                r = 0.72f + 0.10f * n;
                g = 0.67f + 0.09f * n;
                b = 0.47f + 0.07f * n;
                float stain = 0.06f * std::sin(x * 0.09f + y * 0.13f) +
                              0.04f * std::sin(y * 0.31f);
                r += stain; g += stain * 0.8f; b += stain * 0.5f;
                if (x > 120 || y > 120) { r *= 0.92f; g *= 0.92f; b *= 0.90f; }
            }
            else if (type == 1) // 地毯
            {
                r = 0.25f + 0.12f * n;
                g = 0.23f + 0.10f * n;
                b = 0.19f + 0.08f * n;
                if ((x + y) % 7 == 0) { r += 0.025f; g += 0.02f; b += 0.015f; }
            }
            else if (type == 2) // 天花板
            {
                r = 0.78f + 0.05f * n;
                g = 0.76f + 0.05f * n;
                b = 0.68f + 0.05f * n;
                if (x % 32 < 2 || y % 32 < 2) { r *= 0.78f; g *= 0.78f; b *= 0.76f; }
                float stain = 0.05f * std::sin(x * 0.07f) * std::cos(y * 0.05f);
                r += stain; g += stain; b += stain * 0.8f;
            }
            else // 灯板
            {
                r = 1.0f; g = 0.97f; b = 0.76f;
                if (x % 32 < 2 || y % 16 < 2) { r *= 0.92f; g *= 0.92f; b *= 0.86f; }
            }

            r = std::min(1.0f, std::max(0.0f, r));
            g = std::min(1.0f, std::max(0.0f, g));
            b = std::min(1.0f, std::max(0.0f, b));
            int idx = (y * S + x) * 4;
            data[idx + 0] = (unsigned char)(r * 255.0f);
            data[idx + 1] = (unsigned char)(g * 255.0f);
            data[idx + 2] = (unsigned char)(b * 255.0f);
            data[idx + 3] = 255;
        }
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return tex;
}

Mesh uploadMesh(const std::vector<Vertex>& verts, GLuint texture,
                glm::vec3 tint, float emissive)
{
    Mesh m;
    m.count = (GLsizei)verts.size();
    m.texture = texture;
    m.tint = tint;
    m.emissive = emissive;

    glGenVertexArrays(1, &m.vao);
    glGenBuffers(1, &m.vbo);
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vertex), verts.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(6 * sizeof(float)));

    glBindVertexArray(0);
    return m;
}

// ---------------- 场景构建 ----------------
void buildScene(Mesh& floorMesh, Mesh& wallMesh, Mesh& ceilMesh, Mesh& lightMesh)
{
    std::vector<Vertex> floorVerts, wallVerts, ceilVerts, lightVerts;

    // 地面：每个格子 2x2 细分，贴合高度场
    for (int r = 0; r < N; ++r)
    {
        for (int c = 0; c < N; ++c)
        {
            for (int i = 0; i < 2; ++i)
            {
                for (int j = 0; j < 2; ++j)
                {
                    float x0 = (c + i * 0.5f) * CELL;
                    float x1 = (c + (i + 1) * 0.5f) * CELL;
                    float z0 = (r + j * 0.5f) * CELL;
                    float z1 = (r + (j + 1) * 0.5f) * CELL;
                    glm::vec3 p00(x0, terrainHeight(x0, z0), z0);
                    glm::vec3 p10(x1, terrainHeight(x1, z0), z0);
                    glm::vec3 p11(x1, terrainHeight(x1, z1), z1);
                    glm::vec3 p01(x0, terrainHeight(x0, z1), z1);
                    glm::vec3 n = terrainNormal((x0 + x1) * 0.5f, (z0 + z1) * 0.5f);
                    addQuad(floorVerts, p00, p10, p11, p01, n,
                            glm::vec2(x0 * 0.28f, z0 * 0.28f),
                            glm::vec2(x1 * 0.28f, z0 * 0.28f),
                            glm::vec2(x1 * 0.28f, z1 * 0.28f),
                            glm::vec2(x0 * 0.28f, z1 * 0.28f));
                }
            }

            // 天花板
            float x0 = c * CELL, x1 = (c + 1) * CELL;
            float z0 = r * CELL, z1 = (r + 1) * CELL;
            addQuad(ceilVerts,
                    glm::vec3(x0, CEIL, z0), glm::vec3(x1, CEIL, z0),
                    glm::vec3(x1, CEIL, z1), glm::vec3(x0, CEIL, z1),
                    glm::vec3(0, -1, 0),
                    glm::vec2(x0 * 0.16f, z0 * 0.16f),
                    glm::vec2(x1 * 0.16f, z0 * 0.16f),
                    glm::vec2(x1 * 0.16f, z1 * 0.16f),
                    glm::vec2(x0 * 0.16f, z1 * 0.16f));

            // 北墙
            if (r == 0 || !openV[r - 1][c])
                addWall(wallVerts, x0, z0, x1, z0, glm::vec3(0, 0, -1));
            // 南墙
            if (r == N - 1 || !openV[r][c])
                addWall(wallVerts, x0, z1, x1, z1, glm::vec3(0, 0, 1));
            // 西墙
            if (c == 0 || !openH[r][c - 1])
                addWall(wallVerts, x0, z0, x0, z1, glm::vec3(-1, 0, 0));
            // 东墙
            if (c == N - 1 || !openH[r][c])
                addWall(wallVerts, x1, z0, x1, z1, glm::vec3(1, 0, 0));
        }
    }

    // 灯板
    for (int r = 0; r < N; ++r)
    {
        for (int c = 0; c < N; ++c)
        {
            if (!lightCell[r][c]) continue;
            float cx = (c + 0.5f) * CELL;
            float cz = (r + 0.5f) * CELL;
            float hx = 1.1f, hz = 0.36f;
            float y = CEIL - 0.025f;
            addQuad(lightVerts,
                    glm::vec3(cx - hx, y, cz - hz), glm::vec3(cx + hx, y, cz - hz),
                    glm::vec3(cx + hx, y, cz + hz), glm::vec3(cx - hx, y, cz + hz),
                    glm::vec3(0, -1, 0),
                    glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(1, 1), glm::vec2(0, 1));
        }
    }

    GLuint wallTex = makeTexture(0);
    GLuint carpetTex = makeTexture(1);
    GLuint ceilTex = makeTexture(2);
    GLuint lightTex = makeTexture(3);

    floorMesh = uploadMesh(floorVerts, carpetTex, glm::vec3(0.95f), 0.0f);
    wallMesh = uploadMesh(wallVerts, wallTex, glm::vec3(1.0f), 0.0f);
    ceilMesh = uploadMesh(ceilVerts, ceilTex, glm::vec3(0.90f), 0.0f);
    lightMesh = uploadMesh(lightVerts, lightTex, glm::vec3(1.0f), 1.6f);
}

// ---------------- 相机/碰撞 ----------------
bool canOccupy(float x, float z)
{
    if (x < 0 || z < 0) return false;
    int c = (int)(x / CELL);
    int r = (int)(z / CELL);
    if (c < 0 || r < 0 || c >= N || r >= N) return false;

    const float margin = 0.30f;
    float lx = x - c * CELL;
    float lz = z - r * CELL;

    if (lx < margin && c > 0 && !openH[r][c - 1]) return false;
    if (lx > CELL - margin && c < N - 1 && !openH[r][c]) return false;
    if (lz < margin && r > 0 && !openV[r - 1][c]) return false;
    if (lz > CELL - margin && r < N - 1 && !openV[r][c]) return false;
    return true;
}

// ---------------- 叠加层（小地图） ----------------
void addOverlayQuad(std::vector<OverlayVertex>& v,
                    float x0, float y0, float x1, float y1,
                    const glm::vec3& color)
{
    v.push_back({x0, y0, color}); v.push_back({x1, y0, color}); v.push_back({x1, y1, color});
    v.push_back({x0, y0, color}); v.push_back({x1, y1, color}); v.push_back({x0, y1, color});
}

void drawOverlay(Shader& overlay, GLuint vao, GLuint vbo,
                 const Camera& camera, int width, int height)
{
    std::vector<OverlayVertex> v;

    float size = std::min(width, height) * 0.27f;
    float x0 = width - size - 26.0f;
    float y0 = 26.0f;
    float cellSize = size / N;

    addOverlayQuad(v, x0 - 6, y0 - 6, x0 + size + 6, y0 + size + 6, glm::vec3(0.01f, 0.015f, 0.015f));
    addOverlayQuad(v, x0 - 2, y0 - 2, x0 + size + 2, y0 + size + 2, glm::vec3(0.12f, 0.16f, 0.14f));

    int pr = (int)(camera.Position.z / CELL);
    int pc = (int)(camera.Position.x / CELL);

    for (int r = 0; r < N; ++r)
    {
        for (int c = 0; c < N; ++c)
        {
            glm::vec3 col(0.18f, 0.20f, 0.16f);
            if (lightCell[r][c]) col = glm::vec3(0.65f, 0.58f, 0.28f);
            if (r == pr && c == pc) col = glm::vec3(0.92f, 0.72f, 0.22f);

            float cx = x0 + c * cellSize;
            float cy = y0 + r * cellSize;
            addOverlayQuad(v, cx + 1, cy + 1, cx + cellSize - 1, cy + cellSize - 1, col);
        }
    }

    // 玩家方向三角形
    float px = x0 + (camera.Position.x / CELL) * cellSize;
    float py = y0 + (camera.Position.z / CELL) * cellSize;
    glm::vec2 dir(camera.Front.x, camera.Front.z);
    if (glm::length(dir) < 0.001f) dir = glm::vec2(0, 1);
    dir = glm::normalize(dir);
    glm::vec2 perp(-dir.y, dir.x);
    glm::vec2 a = glm::vec2(px, py) + dir * 7.0f;
    glm::vec2 b = glm::vec2(px, py) - dir * 4.0f + perp * 4.0f;
    glm::vec2 c = glm::vec2(px, py) - dir * 4.0f - perp * 4.0f;
    glm::vec3 red(0.95f, 0.25f, 0.18f);
    v.push_back({a.x, a.y, red}); v.push_back({b.x, b.y, red}); v.push_back({c.x, c.y, red});

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    overlay.use();
    overlay.setVec2("uScreen", (float)width, (float)height);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(OverlayVertex), v.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)v.size());

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glBindVertexArray(0);
}

// ---------------- 渲染 ----------------
void setLightUniforms(Shader& shader, float time)
{
    shader.setInt("uLightCount", (int)lights.size());
    for (size_t i = 0; i < lights.size() && i < 8; ++i)
    {
        std::string base = "uLight";
        std::string idx = "[" + std::to_string(i) + "]";
        float flicker = 0.78f + 0.22f * std::sin(time * 3.1f + (float)i * 1.7f);
        if (i == 0 && std::sin(time * 0.63f) > 0.965f) flicker *= 0.15f;
        shader.setVec3("uLightPos" + idx, lights[i].pos);
        shader.setVec3("uLightColor" + idx, lights[i].color);
        shader.setFloat("uLightPower" + idx, lights[i].power * flicker);
    }
}

void renderScene(Shader& shader, Shader& overlay,
                 GLuint overlayVao, GLuint overlayVbo,
                 Camera& camera, Mesh& floorMesh, Mesh& wallMesh,
                 Mesh& ceilMesh, Mesh& lightMesh,
                 int width, int height, float time)
{
    glViewport(0, 0, width, height);
    glClearColor(0.012f, 0.014f, 0.014f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glm::mat4 projection = glm::perspective(glm::radians(70.0f),
                                            (float)width / (float)std::max(1, height),
                                            0.08f, 120.0f);
    glm::mat4 view = camera.GetViewMatrix();
    glm::mat4 model = glm::mat4(1.0f);

    shader.use();
    shader.setMat4("uModel", model);
    shader.setMat4("uView", view);
    shader.setMat4("uProjection", projection);
    shader.setVec3("uViewPos", camera.Position);
    shader.setVec3("uFogColor", glm::vec3(0.035f, 0.040f, 0.038f));
    shader.setFloat("uFogDensity", 0.045f);
    shader.setInt("uTexture", 0);
    setLightUniforms(shader, time);

    Mesh* meshes[4] = {&floorMesh, &wallMesh, &ceilMesh, &lightMesh};
    for (Mesh* m : meshes)
    {
        shader.setVec3("uTint", m->tint);
        shader.setFloat("uEmissive", m->emissive);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m->texture);
        glBindVertexArray(m->vao);
        glDrawArrays(GL_TRIANGLES, 0, m->count);
    }
    glBindVertexArray(0);

    drawOverlay(overlay, overlayVao, overlayVbo, camera, width, height);
}

// ---------------- 输入 ----------------
Camera* gCamera = nullptr;
bool firstMouse = true;
float lastX = 640.0f;
float lastY = 360.0f;

void framebufferSizeCallback(GLFWwindow*, int width, int height)
{
    glViewport(0, 0, width, height);
}

void mouseCallback(GLFWwindow*, double xpos, double ypos)
{
    if (!gCamera) return;
    if (firstMouse)
    {
        lastX = (float)xpos;
        lastY = (float)ypos;
        firstMouse = false;
    }
    float xoffset = (float)xpos - lastX;
    float yoffset = lastY - (float)ypos;
    lastX = (float)xpos;
    lastY = (float)ypos;
    gCamera->ProcessMouseMovement(xoffset, yoffset);
}

void processInput(GLFWwindow* window, float dt)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);
    if (!gCamera) return;

    glm::vec3 front = glm::normalize(glm::vec3(gCamera->Front.x, 0.0f, gCamera->Front.z));
    glm::vec3 right = glm::normalize(glm::cross(front, glm::vec3(0, 1, 0)));
    glm::vec3 move(0.0f);

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) move += front;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) move -= front;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) move += right;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) move -= right;

    if (glm::length(move) > 0.0f)
    {
        move = glm::normalize(move);
        float speed = 3.2f * dt;
        glm::vec3 candidate = gCamera->Position + move * speed;

        if (canOccupy(candidate.x, gCamera->Position.z)) gCamera->Position.x = candidate.x;
        if (canOccupy(gCamera->Position.x, candidate.z)) gCamera->Position.z = candidate.z;
    }

    gCamera->Position.y = terrainHeight(gCamera->Position.x, gCamera->Position.z) + EYE;
}

// ---------------- 截图模式 ----------------
void writePPM(const std::string& path, int width, int height, const std::vector<unsigned char>& pixels)
{
    std::ofstream f(path, std::ios::binary);
    f << "P6\n" << width << " " << height << "\n255\n";
    for (int y = height - 1; y >= 0; --y)
        f.write((const char*)&pixels[(size_t)y * width * 3], (std::streamsize)width * 3);
}

void captureShots(Shader& shader, Shader& overlay, GLuint overlayVao, GLuint overlayVbo,
                  Mesh& floorMesh, Mesh& wallMesh, Mesh& ceilMesh, Mesh& lightMesh,
                  int width, int height)
{
    _mkdir("shots");

    std::vector<std::pair<int, int>> cells;
    std::set<std::pair<int, int>> seen;
    auto addCell = [&](int r, int c) {
        if (seen.insert({r, c}).second) cells.push_back({r, c});
    };
    addCell(0, 0);
    for (int r = 0; r < N; ++r)
        for (int c = 0; c < N; ++c)
            if (lightCell[r][c]) addCell(r, c);
    for (int r = 0; r < N && cells.size() < 10; ++r)
        for (int c = 0; c < N && cells.size() < 10; ++c)
            if (openH[r][c] || openV[r][c]) addCell(r, c);

    int shot = 0;
    for (auto& p : cells)
    {
        if (shot >= 6) break;
        int r = p.first, c = p.second;
        float x = (c + 0.5f) * CELL;
        float z = (r + 0.5f) * CELL;

        float yaw = 0.0f;
        if (c + 1 < N && openH[r][c]) yaw = 0.0f;
        else if (r + 1 < N && openV[r][c]) yaw = 90.0f;
        else if (c > 0 && openH[r][c - 1]) yaw = 180.0f;
        else if (r > 0 && openV[r - 1][c]) yaw = -90.0f;

        Camera cam(glm::vec3(x, terrainHeight(x, z) + EYE, z),
                   glm::vec3(0, 1, 0), yaw, -3.0f);

        float t = 0.7f + shot * 0.9f;
        renderScene(shader, overlay, overlayVao, overlayVbo, cam,
                    floorMesh, wallMesh, ceilMesh, lightMesh, width, height, t);
        glFinish();

        std::vector<unsigned char> pixels((size_t)width * height * 3);
        glReadBuffer(GL_BACK);
        glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());

        std::ostringstream name;
        name << "shots/shot" << (shot + 1) << ".ppm";
        writePPM(name.str(), width, height, pixels);
        std::cout << "captured " << name.str() << std::endl;
        ++shot;
    }
}

// ---------------- 主程序 ----------------
int main(int argc, char** argv)
{
    bool capture = (argc > 1 && std::string(argv[1]) == "--capture");
    int seed = capture ? 12345 : (int)std::time(nullptr);
    rng.seed(seed);

    generateMaze();

    if (!glfwInit())
    {
        std::cout << "Failed to init GLFW" << std::endl;
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);
    if (capture) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    const int WIDTH = 1280;
    const int HEIGHT = 720;
    GLFWwindow* window = glfwCreateWindow(WIDTH, HEIGHT, "Backrooms | loading...", NULL, NULL);
    if (!window)
    {
        std::cout << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
    glfwSetCursorPosCallback(window, mouseCallback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cout << "Failed to initialize GLAD" << std::endl;
        return -1;
    }

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_MULTISAMPLE);

    Shader shader("shaders/backrooms.vert", "shaders/backrooms.frag");
    Shader overlayShader("shaders/overlay.vert", "shaders/overlay.frag");

    Mesh floorMesh, wallMesh, ceilMesh, lightMesh;
    buildScene(floorMesh, wallMesh, ceilMesh, lightMesh);

    GLuint overlayVao = 0, overlayVbo = 0;
    glGenVertexArrays(1, &overlayVao);
    glGenBuffers(1, &overlayVbo);
    glBindVertexArray(overlayVao);
    glBindBuffer(GL_ARRAY_BUFFER, overlayVbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(OverlayVertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(OverlayVertex), (void*)(2 * sizeof(float)));
    glBindVertexArray(0);

    if (capture)
    {
        captureShots(shader, overlayShader, overlayVao, overlayVbo,
                     floorMesh, wallMesh, ceilMesh, lightMesh, WIDTH, HEIGHT);
        glfwTerminate();
        return 0;
    }

    float startX = 0.5f * CELL;
    float startZ = 0.5f * CELL;
    Camera camera(glm::vec3(startX, terrainHeight(startX, startZ) + EYE, startZ),
                  glm::vec3(0, 1, 0), -90.0f, 0.0f);
    gCamera = &camera;

    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    double lastFrame = glfwGetTime();
    double fpsTimer = lastFrame;
    int frames = 0;
    float fps = 0.0f;
    double titleTimer = 0.0;

    while (!glfwWindowShouldClose(window))
    {
        double now = glfwGetTime();
        float dt = (float)(now - lastFrame);
        lastFrame = now;
        frames++;
        if (now - fpsTimer >= 0.5)
        {
            fps = (float)(frames / (now - fpsTimer));
            frames = 0;
            fpsTimer = now;
        }

        processInput(window, dt);

        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        renderScene(shader, overlayShader, overlayVao, overlayVbo, camera,
                    floorMesh, wallMesh, ceilMesh, lightMesh, w, h, (float)now);

        if (now - titleTimer > 0.25)
        {
            std::ostringstream title;
            title << "Backrooms | FPS " << std::fixed << std::setprecision(1) << fps
                  << " | Pos (" << std::setprecision(2)
                  << camera.Position.x << ", " << camera.Position.y << ", " << camera.Position.z << ")";
            glfwSetWindowTitle(window, title.str().c_str());
            titleTimer = now;
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwTerminate();
    return 0;
}





