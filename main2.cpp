#include "include/glad/glad.h"
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/constants.hpp>
#include <iostream>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <cmath>
#include <limits>
#include <fstream>
#include <string>
#include <filesystem>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <algorithm>
#include <array>
#include <random>
#include <cstring>
#include <ctime>
#include <cstdint>
#include <cstdio>
#include <future>
#include <regex>
#include <queue>
#include <SFML/Audio.hpp>
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "include/nlohmann/json.hpp"
#include "FastNoiseLite.h"

using json = nlohmann::json;
namespace fs = std::filesystem;

// ----------------------------------------------------------------------
// Глобальные объекты шума
// ----------------------------------------------------------------------
FastNoiseLite mountainNoise;
FastNoiseLite riverNoise;
FastNoiseLite biomeNoiseA;
FastNoiseLite biomeNoiseB;
FastNoiseLite treeNoise;
FastNoiseLite detailNoise;
FastNoiseLite seaLevelNoise;
FastNoiseLite transitionNoise;

// ----------------------------------------------------------------------
// Окно и камера
// ----------------------------------------------------------------------
const unsigned int SCR_WIDTH = 1280;
const unsigned int SCR_HEIGHT = 720;
const int BLOCK_UNKNOWN = -1;

glm::vec3 cameraPos   = glm::vec3(0.0f, 200.0f,  0.0f);
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 cameraUp    = glm::vec3(0.0f, 1.0f,  0.0f);

float yaw   = -90.0f;
float pitch =  0.0f;
double lastX = SCR_WIDTH / 2.0;
double lastY = SCR_HEIGHT / 2.0;
bool firstMouse = true;
float deltaTime = 0.0f;
float lastFrame = 0.0f;


enum class CameraMode { FirstPerson, ThirdPersonBack };
CameraMode cameraMode = CameraMode::FirstPerson;
glm::vec3 gameplayRayOrigin = cameraPos;
glm::vec3 gameplayRayDir = cameraFront;
glm::vec3 renderCameraPos = cameraPos;
float thirdPersonDistance = 3.2f;

unsigned int playerTexHead = 0, playerTexBody = 0, playerTexArmL = 0, playerTexArmR = 0, playerTexLegL = 0, playerTexLegR = 0;
unsigned int playerVAO = 0, playerVBO = 0;
unsigned int underwaterOverlayTexture = 0;

// ----------------------------------------------------------------------
// Параметры чанков
// ----------------------------------------------------------------------
const int CHUNK_SIZE_X = 16;
const int CHUNK_SIZE_Z = 16;
const int CHUNK_SIZE_Y = 256;
const int CHUNK_VOLUME = CHUNK_SIZE_X * CHUNK_SIZE_Y * CHUNK_SIZE_Z;

// ----------------------------------------------------------------------
// Физика и коллизии
// ----------------------------------------------------------------------
glm::vec3 playerVelocity = glm::vec3(0.0f);
bool isOnGround = false;
const float GRAVITY = -32.0f;
const float JUMP_POWER = 8.94f;
const float PLAYER_HEIGHT = 1.8f;
const float PLAYER_WIDTH = 0.6f;
const float EYE_HEIGHT = 1.62f;
const float WALK_SPEED = 4.317f;
int playerHealth = 20;
const int MAX_PLAYER_HEALTH = 20;
int playerFood = 20;
const int MAX_PLAYER_FOOD = 20;
float playerSaturation = 5.0f;
float playerExhaustion = 0.0f;
float naturalRegenerationTimer = 0.0f;
float starvationTimer = 0.0f;
float fallDistance = 0.0f;
float lastGroundY = 0.0f;
bool wasOnGround = false;
float invulnerabilityTimer = 0.0f;
const float INVULNERABILITY_DURATION = 0.5f; // 10 тиков (0.5 секунды) неуязвимости после получения урона, как в Minecraft
bool jumpKeyWasPressed = false;
float heldJumpRepeatTimer = 0.0f;
const float HELD_JUMP_REPEAT_DELAY = 0.25f; // Задержка автопрыжка только при зажатом Space (5 тиков)
const float MIN_FALL_DAMAGE_HEIGHT = 3.0f; // Минимальная высота для получения урона (3 блока)
const float MAX_FALL_DAMAGE_HEIGHT = 23.0f; // Высота, с которой урон максимален (23 блока)
// ----------------------------------------------------------------------
// Таблица твёрдости блоков и светимости
// ----------------------------------------------------------------------
bool isSolidBlockFast[256] = {false};
bool blockHasAlpha[256] = {false};
bool blockDrawsSameAlphaFaces[256] = {false};
int blockLightEmission[256] = {0};
int blockOpacity[256] = {0};
int maxBlockLightRadius = 0;

constexpr int WORLD_VERTEX_FLOATS = 13;
constexpr int BLOCK_GRASS = 1;
constexpr int BLOCK_OAK_LEAVES = 7;

struct BiomeColorMap {
    std::vector<unsigned char> pixels;
    int width = 0;
    int height = 0;
    glm::vec3 fallback = glm::vec3(1.0f);
    bool loaded() const { return !pixels.empty() && width > 0 && height > 0; }
};

BiomeColorMap grassColorMap;
BiomeColorMap foliageColorMap;
unsigned int grassSideOverlayTexture = 0;

struct Slider {
    float relX, relY;      // Относительные координаты центра (0-1)
    float relW, relH;      // Относительные размеры
    float absX, absY, absW, absH; // Абсолютные координаты
    const char* label;     // Название параметра
    float minValue;        // Минимальное значение
    float maxValue;        // Максимальное значение
    float* value;          // Указатель на текущее значение
    float step;            // Шаг изменения
    bool isDragging;       // Перетаскивается ли ползунок
    int decimalPlaces;     // Количество знаков после запятой для отображения
};

// Прототипы функций
int getBlockAt(int wx, int wy, int wz);
void setBlockAt(int wx, int wy, int wz, int type);
int getBlockAtForMesh(int wx, int wy, int wz);
void integratePendingChunkData(int maxPerFrame);
void buildChunkMeshesNearCamera(int maxPerFrame);
void rebuildChunkMeshesImmediatelyAround(int cx, int cz, int lx, int lz);
void processPendingLightMeshRebuilds(int maxPerFrame);
void processPendingInteractionMeshRebuilds(int maxPerFrame);
void scheduleSkyLightColumnsAroundAsync(int x, int z);
void processPendingSkyLightColumnUpdates(int maxColumnsPerFrame);
void initReticle();
void evaluateDayNightCycle(float t, glm::vec3& sunDir, float& sunInt, float& amb, glm::vec3& sky);
void checkShaderErrors(unsigned int s, const std::string& t);
void checkProgramErrors(unsigned int p);
bool deleteSelectedWorld();
bool isWorldButtonEnabled(int buttonIndex);
void updateMainMenuOptions(GLFWwindow* window);
void renderMainMenuOptions(int screenW, int screenH);
void handleMainMenuOptionsClick(GLFWwindow* window, int button);
void updateOptionsLayout(int screenW, int screenH);
float calculateFallDamage(float distance);
void applyDamage(int damage);
bool isPlayerInWater();
void scanAmbientSounds();
void playRandomAmbientSound();
void renderSingleBlockModel(int blockType);
int getBlockAtPoint(const glm::vec3& point);
int getBlockUnderCamera(const glm::vec3& cameraPosition, const glm::vec3& feetPosition);
void renderItemIconFlat(int itemId, int screenX, int screenY, int size, int screenW, int screenH);
void initCloudLayer();
void initCelestialBodies();
void initStarField();
void renderStars(float currentTime, const glm::vec3& sunDir, const glm::mat4& view, const glm::mat4& proj);
void renderSkyHorizonGlow(const glm::vec3& sunDir, const glm::mat4& view, const glm::mat4& proj);
void renderCelestialBodies(float currentTime, const glm::vec3& sunDir);

void initPlayerRenderer();
void renderPlayerModel(const glm::vec3& feetPos, const glm::vec3& lookDir, float currentTime);
void updateGameplayCamera();
void renderCloudLayer(float currentTime);
void renderRainLayer(float currentTime);
void initBiomeColorAssets();
glm::vec3 getBiomeTintColor(int wx, int wz, bool foliage);
bool isBiomeTintedGuiBlockFace(int blockType, int faceIdx, bool& foliage);
glm::vec3 getGuiBiomeTintColor(bool foliage);
void addFaceToVertices(std::vector<float>& verts, 
    glm::vec3 v1, glm::vec3 v2, glm::vec3 v3, glm::vec3 v4,
    glm::vec3 normal, float uOffset);
    struct InventoryItem {
        int blockType;      // Тип блока (1-255)
        int count;          // Количество
    };
    
    // Единый инвентарь игрока: 4x9 (36 слотов).
    // Последние 9 слотов [27..35] используются как хотбар и в HUD, и в меню инвентаря.
    InventoryItem playerInventoryItems[36] = {
        {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
        {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
        {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
        {1, 64}, {2, 64}, {3, 64}, {4, 64}, {5, 8}, {6, 64}, {7, 64}, {8, 32}, {12, 16}
    };
void drawDimOverlay(int screenW, int screenH, float alpha);
void renderInventory(int screenW, int screenH);
void syncInventoryHotbarFromGameHotbar();
unsigned int loadUITexture(const char* path);
unsigned int loadTextureStrip(const char* path, bool forceAlpha = false);
bool loadItemConfig(const std::string& path);
void drawRectangle(float x, float y, float w, float h, unsigned int texture, int screenW, int screenH);
void drawRectangleUV(float x, float y, float w, float h, unsigned int texture, int screenW, int screenH, float u0, float v0, float u1, float v1);
float fitMinecraftTextScale(const std::string& text, float maxWidth, float maxHeight);
void drawMinecraftTextCentered(const std::string& text, float centerX, float centerY, float scale, int screenW, int screenH, const glm::vec4& color);
const char* tr(const char* en, const char* ru, const char* jp);
extern double mouseX, mouseY;
extern bool gameStarted;
// Добавьте эти строки в секцию прототипов функций (примерно строка 63)
struct Slider;
void loadSliderTextures();
void updateSliderPosition(Slider& slider, int screenW, int screenH);
void updateSliderPositions(std::vector<Slider>& sliders, int screenW, int screenH);
std::string formatSliderValue(float value, int decimalPlaces);
bool isMouseOverSlider(const Slider& slider, double mouseX, double mouseY);
void drawSlider(const Slider& slider, int screenW, int screenH);
bool handleSliderClick(Slider& slider, double mouseX, double mouseY);
void handleSliderDrag(Slider& slider, double mouseX, double mouseY);
void releaseSlider(Slider& slider);
void initFOVSlider(std::vector<Slider>& sliders);
bool isWaterBlockAt(float x, float y, float z);
bool isCameraUnderwater();
void renderUnderwaterOverlay(int screenW, int screenH, float currentTime);


// ----------------------------------------------------------------------
// Реализация коллизий (без изменений)
// ----------------------------------------------------------------------
bool isSolidBlock(int blockId) {
    return blockId != 0 && blockId != 5;
}

inline bool isSolid(int blockId) {
    return isSolidBlockFast[blockId & 0xFF];
}

bool checkPlayerCollision(const glm::vec3& feetPos) {
    float halfWidth = PLAYER_WIDTH * 0.5f;
    glm::vec3 minCorner = feetPos + glm::vec3(-halfWidth, 0.0f, -halfWidth);
    glm::vec3 maxCorner = feetPos + glm::vec3( halfWidth, PLAYER_HEIGHT,  halfWidth);
    
    int minX = static_cast<int>(std::ceil(minCorner.x - 0.5f));
    int maxX = static_cast<int>(std::floor(maxCorner.x + 0.5f));
    int minY = static_cast<int>(std::ceil(minCorner.y - 0.5f));
    int maxY = static_cast<int>(std::floor(maxCorner.y + 0.5f));
    int minZ = static_cast<int>(std::ceil(minCorner.z - 0.5f));
    int maxZ = static_cast<int>(std::floor(maxCorner.z + 0.5f));
    
    for (int x = minX; x <= maxX; ++x) {
        for (int y = minY; y <= maxY; ++y) {
            for (int z = minZ; z <= maxZ; ++z) {
                int blockId = getBlockAt(x, y, z);
                if (isSolid(blockId)) {
                    glm::vec3 blockMin(x - 0.5f, y - 0.5f, z - 0.5f);
                    glm::vec3 blockMax(x + 0.5f, y + 0.5f, z + 0.5f);
                    if (minCorner.x <= blockMax.x && maxCorner.x >= blockMin.x &&
                        minCorner.y <= blockMax.y && maxCorner.y >= blockMin.y &&
                        minCorner.z <= blockMax.z && maxCorner.z >= blockMin.z) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

bool isOnGroundCheck(const glm::vec3& feetPos) {
    glm::vec3 below = feetPos;
    below.y -= 0.05f;
    return checkPlayerCollision(below);
}

glm::vec3 applyCollision(const glm::vec3& oldFeetPos, const glm::vec3& delta) {
    glm::vec3 newFeetPos = oldFeetPos;
    glm::vec3 actualDelta(0.0f);
    constexpr float COLLISION_STEP = 0.01f;
    
    // Обработка X
    newFeetPos.x += delta.x;
    if (checkPlayerCollision(newFeetPos)) {
        newFeetPos.x = oldFeetPos.x;
        const float direction = (delta.x > 0.0f) ? 1.0f : -1.0f;
        for (float t = COLLISION_STEP; t <= std::abs(delta.x); t += COLLISION_STEP) {
            newFeetPos.x = oldFeetPos.x + direction * t;
            if (checkPlayerCollision(newFeetPos)) {
                newFeetPos.x -= direction * COLLISION_STEP;
                break;
            }
        }
    }
    actualDelta.x = newFeetPos.x - oldFeetPos.x;
    
    // Обработка Z
    newFeetPos.z += delta.z;
    if (checkPlayerCollision(newFeetPos)) {
        newFeetPos.z = oldFeetPos.z;
        const float direction = (delta.z > 0.0f) ? 1.0f : -1.0f;
        for (float t = COLLISION_STEP; t <= std::abs(delta.z); t += COLLISION_STEP) {
            newFeetPos.z = oldFeetPos.z + direction * t;
            if (checkPlayerCollision(newFeetPos)) {
                newFeetPos.z -= direction * COLLISION_STEP;
                break;
            }
        }
    }
    actualDelta.z = newFeetPos.z - oldFeetPos.z;
    
    // Проверяем, были ли мы в воздухе до обработки Y
    bool wasFalling = playerVelocity.y < 0.0f && !wasOnGround;
    
    // Проверяем, находимся ли мы в воде (по голове или ногам)
    bool inWater = isPlayerInWater();
    
    // Обработка Y
    newFeetPos.y += delta.y;
    if (checkPlayerCollision(newFeetPos)) {
        // Урон от падения — ТОЛЬКО если не в воде
        if (wasFalling && fallDistance > MIN_FALL_DAMAGE_HEIGHT && !inWater) {
            float damage = calculateFallDamage(fallDistance);
            if (damage > 0) {
                applyDamage(static_cast<int>(damage));
            }
        }
        
        // Обнуляем вертикальную скорость при столкновении
        if (delta.y > 0.0f) playerVelocity.y = 0.0f;
        else if (delta.y < 0.0f) playerVelocity.y = 0.0f;
        
        // Сброс расстояния падения при приземлении
        fallDistance = 0.0f;
        
        // Точное размещение на поверхности
        newFeetPos.y = oldFeetPos.y;
        const float direction = (delta.y > 0.0f) ? 1.0f : -1.0f;
        for (float t = COLLISION_STEP; t <= std::abs(delta.y); t += COLLISION_STEP) {
            newFeetPos.y = oldFeetPos.y + direction * t;
            if (checkPlayerCollision(newFeetPos)) {
                newFeetPos.y -= direction * COLLISION_STEP;
                break;
            }
        }
    }
    actualDelta.y = newFeetPos.y - oldFeetPos.y;
    
    // Обновление состояния "на земле"
    bool wasOnGroundPrevious = wasOnGround;
    isOnGround = isOnGroundCheck(newFeetPos);
    
    // Отслеживание дистанции падения
    if (!isOnGround && wasOnGroundPrevious) {
        // Начало падения
        lastGroundY = newFeetPos.y;
        fallDistance = 0.0f;
    } else if (!isOnGround && !wasOnGroundPrevious) {
        // В воздухе - обновляем дистанцию падения (но не в воде)
        if (!inWater) {
            fallDistance = lastGroundY - newFeetPos.y;
        }
    } else if (isOnGround) {
        // На земле - сбрасываем
        fallDistance = 0.0f;
        lastGroundY = newFeetPos.y;
    }
    
    wasOnGround = isOnGround;
    return actualDelta;
}

void placePlayerOnGround() {
    glm::vec3 feetPos = cameraPos - glm::vec3(0.0f, EYE_HEIGHT, 0.0f);
    while (feetPos.y > -10.0f && !checkPlayerCollision(feetPos)) {
        feetPos.y -= 0.1f;
    }
    while (feetPos.y < CHUNK_SIZE_Y && checkPlayerCollision(feetPos)) {
        feetPos.y += 0.05f;
    }
    feetPos.y -= 0.05f;
    cameraPos = feetPos + glm::vec3(0.0f, EYE_HEIGHT, 0.0f);
    playerVelocity = glm::vec3(0.0f);
    isOnGround = true;
    wasOnGround = true; // ДОБАВЬТЕ ЭТУ СТРОКУ
    fallDistance = 0.0f; // ДОБАВЬТЕ ЭТУ СТРОКУ
    lastGroundY = feetPos.y; // ДОБАВЬТЕ ЭТУ СТРОКУ
}

// ----------------------------------------------------------------------
// Типы блоков
// ----------------------------------------------------------------------
struct BlockType {
    int id;
    std::string name;
    unsigned int textureID;
    int lightEmission = 0;
    bool transparent = false;
    int textureParts = 3;  // Количество частей в текстурной полосе (3, 4 или 6)
};
std::unordered_map<int, BlockType> blockTypes;

// Alpha-блоки, заданные прямо в коде, имеют приоритет над blocks.json.
// Такие блоки пропускают свет и могут рисовать грани рядом с таким же блоком.
// Грани рядом с непрозрачными блоками скрываются, чтобы листва не мерцала внутри стволов/земли.
// Если id не указан здесь, transparent берётся из blocks.json и ведёт себя как стекло:
// свет проходит, но внутренние грани между одинаковыми alpha-блоками скрываются.
const std::unordered_set<int> codeAlphaBlocks = {
    BLOCK_OAK_LEAVES // oak_leaves
};

int currentBlockType = 1;

struct ItemType {
    int id = 0;
    std::string name;
    std::string displayName;
    int maxStack = 64;
    bool isBlock = true;
    unsigned int textureID = 0;
};
std::unordered_map<int, ItemType> itemTypes;

// ----------------------------------------------------------------------
// Звуки (без изменений)
// ----------------------------------------------------------------------
struct SoundSet {
    std::vector<sf::SoundBuffer> buffers;
    bool empty() const { return buffers.empty(); }
    const sf::SoundBuffer& getRandom() const {
        static std::random_device rd;
        static std::mt19937 gen(rd());
        std::uniform_int_distribution<> dis(0, buffers.size() - 1);
        return buffers[dis(gen)];
    }
};

class SoundManager {
public:
    SoundManager() {
        volumes["hit"] = 100.0f;
        volumes["place"] = 80.0f;
        volumes["step"] = 60.0f;
        volumes["interact"] = 100.0f;
        volumes["hurt"] = 100.0f;
        volumes["ui"] = 90.0f;
    }

    void loadSoundsForBlock(int blockId, const std::string& basePath, const std::string& pattern) {
        std::string fullPattern = basePath + pattern;
        std::regex re;
        std::string regexStr = std::regex_replace(pattern, std::regex("\\*"), ".*");
        re = std::regex(regexStr, std::regex::icase);

        for (const auto& entry : fs::directory_iterator(basePath)) {
            if (entry.is_regular_file()) {
                std::string filename = entry.path().filename().string();
                if (std::regex_match(filename, re)) {
                    sf::SoundBuffer buffer;
                    if (buffer.loadFromFile(entry.path().string())) {
                        soundSets[blockId][getCategoryFromPattern(pattern)].buffers.push_back(std::move(buffer));
                    } else {
                        std::cerr << "Failed to load sound: " << entry.path() << std::endl;
                    }
                }
            }
        }
    }

    void play(int blockId, const std::string& category, bool gameStarted) {
        if (!gameStarted) return;
        auto it = soundSets.find(blockId);
        if (it == soundSets.end()) return;
        auto catIt = it->second.find(category);
        if (catIt == it->second.end() || catIt->second.empty()) return;
    
        static std::vector<std::unique_ptr<sf::Sound>> activeSounds;
        activeSounds.erase(std::remove_if(activeSounds.begin(), activeSounds.end(),
            [](const std::unique_ptr<sf::Sound>& s) { return s->getStatus() == sf::Sound::Status::Stopped; }), activeSounds.end());
        if (activeSounds.size() > 32) return;
    
        auto sound = std::make_unique<sf::Sound>(catIt->second.getRandom());
        sound->setVolume(volumes[category]);
        sound->play();
        activeSounds.push_back(std::move(sound));
    }

    void setVolume(const std::string& category, float vol) {
        volumes[category] = vol;
    }
    void loadPlayerSound(const std::string& category, const std::string& filePath) {
        sf::SoundBuffer buffer;
        if (buffer.loadFromFile(filePath)) {
            playerSounds[category].buffers.push_back(std::move(buffer));
        } else {
            std::cerr << "Failed to load player sound: " << filePath << std::endl;
        }
    }

    // ДОБАВЬТЕ ЭТОТ МЕТОД для воспроизведения звуков игрока
    void playPlayerSound(const std::string& category, bool gameStarted) {
        if (!gameStarted) return;
        auto it = playerSounds.find(category);
        if (it == playerSounds.end() || it->second.empty()) return;
    
        static std::vector<std::unique_ptr<sf::Sound>> activeSounds;
        activeSounds.erase(std::remove_if(activeSounds.begin(), activeSounds.end(),
            [](const std::unique_ptr<sf::Sound>& s) { return s->getStatus() == sf::Sound::Status::Stopped; }), activeSounds.end());
        if (activeSounds.size() > 32) return;
    
        auto sound = std::make_unique<sf::Sound>(it->second.getRandom());
        sound->setVolume(volumes[category]);
        sound->play();
        activeSounds.push_back(std::move(sound));
    }

    void playUISound(const std::string& category) {
        auto it = playerSounds.find(category);
        if (it == playerSounds.end() || it->second.empty()) return;

        static std::vector<std::unique_ptr<sf::Sound>> activeSounds;
        activeSounds.erase(std::remove_if(activeSounds.begin(), activeSounds.end(),
            [](const std::unique_ptr<sf::Sound>& s) { return s->getStatus() == sf::Sound::Status::Stopped; }), activeSounds.end());
        if (activeSounds.size() > 32) return;

        auto sound = std::make_unique<sf::Sound>(it->second.getRandom());
        sound->setVolume(volumes[category]);
        sound->play();
        activeSounds.push_back(std::move(sound));
    }
private:
    std::unordered_map<int, std::unordered_map<std::string, SoundSet>> soundSets;
    std::unordered_map<std::string, SoundSet> playerSounds;
    std::unordered_map<std::string, float> volumes;

    std::string getCategoryFromPattern(const std::string& pattern) {
        if (pattern.find("hit") != std::string::npos) return "hit";
        if (pattern.find("place") != std::string::npos) return "place";
        if (pattern.find("step") != std::string::npos) return "step";
        if (pattern.find("interact") != std::string::npos) return "interact";
        return "hit";
    }
};

SoundManager soundManager;

// ----------------------------------------------------------------------
// Сохранение/загрузка чанков (расширено для освещения)
// ----------------------------------------------------------------------
const std::string SAVES_ROOT_DIR = "saves";

struct WorldSummary {
    std::string folderName;
    std::string displayName;
    std::string gameMode;
    fs::file_time_type lastPlayed{};
};

std::string currentWorldFolderName;
std::string currentWorldDisplayName;
std::string selectedWorldFolderName;
int currentWorldSeed = 0;
std::vector<WorldSummary> availableWorlds;

fs::path getSavesRootPath() {
    return fs::path(SAVES_ROOT_DIR);
}

fs::path getWorldPath(const std::string& folderName) {
    return getSavesRootPath() / folderName;
}

fs::path getCurrentWorldPath() {
    return currentWorldFolderName.empty() ? fs::path() : getWorldPath(currentWorldFolderName);
}

fs::path getChunksPath(const std::string& folderName) {
    return getWorldPath(folderName) / "chunks";
}

fs::path getCurrentChunksPath() {
    return currentWorldFolderName.empty() ? fs::path() : getCurrentWorldPath() / "chunks";
}

fs::path getWorldMetaPath(const std::string& folderName) {
    return getWorldPath(folderName) / "world.json";
}

fs::path getCurrentWorldMetaPath() {
    return currentWorldFolderName.empty() ? fs::path() : getCurrentWorldPath() / "world.json";
}

struct ChunkHeader {
    char magic[4];
    uint32_t version;
    int32_t cx;
    int32_t cz;
    uint32_t timestamp;
    uint32_t blockCount;
    uint32_t reserved;
};

struct PackedBlock {
    uint16_t x;
    uint16_t y;
    uint16_t z;
    uint8_t id;
    uint8_t skyLight;
    uint8_t blockLight;
};

struct hash_ivec2 {
    size_t operator()(const glm::ivec2& v) const {
        return ((v.x * 73856093) ^ (v.y * 19349663));
    }
};

struct ChunkData {
    glm::ivec2 pos;
    std::vector<int> blocks;
    std::vector<uint8_t> skyLight;
    std::vector<uint8_t> blockLight;
    bool valid = false;
    bool lightDirty = false;
    ChunkData(int cx, int cz) : pos(cx, cz) {
        blocks.resize(CHUNK_VOLUME, 0);
        skyLight.resize(CHUNK_VOLUME, 0);
        blockLight.resize(CHUNK_VOLUME, 0);
    }
};

int generateWorldSeed() {
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_int_distribution<> dis(1, 999999);
    return dis(gen);
}

void resetPlayerStateForNewWorld() {
    cameraPos = glm::vec3(0.0f, 200.0f, 0.0f);
    yaw = -90.0f;
    pitch = 0.0f;
    cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
    playerVelocity = glm::vec3(0.0f);
    isOnGround = false;
    wasOnGround = false;
    fallDistance = 0.0f;
    lastGroundY = 0.0f;
    invulnerabilityTimer = 0.0f;
    jumpKeyWasPressed = false;
    heldJumpRepeatTimer = 0.0f;
    playerHealth = MAX_PLAYER_HEALTH;
    playerFood = MAX_PLAYER_FOOD;
    playerSaturation = 5.0f;
    playerExhaustion = 0.0f;
    naturalRegenerationTimer = starvationTimer = 0.0f;
    firstMouse = true;
}

bool saveCurrentWorldMetadata() {
    if (currentWorldFolderName.empty()) return false;

    fs::path worldPath = getCurrentWorldPath();
    fs::create_directories(worldPath);
    fs::create_directories(getCurrentChunksPath());

    json metadata;
    metadata["name"] = currentWorldDisplayName.empty() ? "New World" : currentWorldDisplayName;
    metadata["folder"] = currentWorldFolderName;
    metadata["seed"] = currentWorldSeed;
    metadata["gameMode"] = "survival";
    metadata["lastPlayed"] = static_cast<int64_t>(std::time(nullptr));
    metadata["player"] = {
        {"x", cameraPos.x},
        {"y", cameraPos.y},
        {"z", cameraPos.z},
        {"yaw", yaw},
        {"pitch", pitch},
        {"health", playerHealth},
        {"food", playerFood},
        {"saturation", playerSaturation}
    };

    std::ofstream out(getCurrentWorldMetaPath());
    if (!out.is_open()) return false;
    out << metadata.dump(2);
    return true;
}

bool loadWorldMetadata(const std::string& folderName, bool applyPlayerState) {
    fs::path metadataPath = getWorldMetaPath(folderName);
    if (!fs::exists(metadataPath)) return false;

    std::ifstream in(metadataPath);
    if (!in.is_open()) return false;

    json metadata = json::parse(in, nullptr, false);
    if (metadata.is_discarded()) return false;

    currentWorldFolderName = folderName;
    currentWorldDisplayName = metadata.value("name", folderName);
    currentWorldSeed = metadata.value("seed", generateWorldSeed());

    if (applyPlayerState && metadata.contains("player")) {
        const auto& player = metadata["player"];
        cameraPos.x = player.value("x", 0.0f);
        cameraPos.y = player.value("y", 200.0f);
        cameraPos.z = player.value("z", 0.0f);
        yaw = player.value("yaw", -90.0f);
        pitch = player.value("pitch", 0.0f);
        cameraFront = glm::normalize(glm::vec3(
            cos(glm::radians(yaw)) * cos(glm::radians(pitch)),
            sin(glm::radians(pitch)),
            sin(glm::radians(yaw)) * cos(glm::radians(pitch))
        ));
        playerHealth = player.value("health", MAX_PLAYER_HEALTH);
        playerFood = std::clamp(player.value("food", MAX_PLAYER_FOOD), 0, MAX_PLAYER_FOOD);
        playerSaturation = std::clamp(player.value("saturation", 5.0f), 0.0f, static_cast<float>(playerFood));
        playerExhaustion = 0.0f;
        naturalRegenerationTimer = starvationTimer = 0.0f;
        playerVelocity = glm::vec3(0.0f);
        isOnGround = false;
        wasOnGround = false;
        fallDistance = 0.0f;
        invulnerabilityTimer = 0.0f;
        jumpKeyWasPressed = false;
        heldJumpRepeatTimer = 0.0f;
        firstMouse = true;
    }

    return true;
}

std::string makeUniqueWorldFolderName() {
    fs::create_directories(getSavesRootPath());
    int index = 1;
    while (true) {
        std::string folderName = "world_" + std::to_string(index);
        if (!fs::exists(getWorldPath(folderName))) return folderName;
        ++index;
    }
}

std::string makeDefaultWorldDisplayName() {
    int index = 1;
    while (true) {
        std::string displayName = (index == 1) ? "New World" : "New World (" + std::to_string(index) + ")";
        bool found = false;
        for (const auto& world : availableWorlds) {
            if (world.displayName == displayName) {
                found = true;
                break;
            }
        }
        if (!found) return displayName;
        ++index;
    }
}

void saveChunkToFile(const fs::path& chunksPath, const glm::ivec2& pos, const std::vector<int>& blocks,
                     const std::vector<uint8_t>& skyLight, const std::vector<uint8_t>& blockLight) {
    if (chunksPath.empty()) return;
    if (!fs::exists(chunksPath)) fs::create_directories(chunksPath);

    fs::path filename = chunksPath / ("chunk_" + std::to_string(pos.x) + "_" + std::to_string(pos.y) + ".bin");
    std::ofstream f(filename, std::ios::binary);
    if (!f.is_open()) return;
    
    std::vector<PackedBlock> packedBlocks;
    packedBlocks.reserve(CHUNK_VOLUME / 4);
    for (int x = 0; x < CHUNK_SIZE_X; ++x)
        for (int y = 0; y < CHUNK_SIZE_Y; ++y)
            for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
                int idx = (x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z;
                int id = blocks[idx];
                if (id != 0 || skyLight[idx] != 0 || blockLight[idx] != 0) {
                    PackedBlock pb;
                    pb.x = static_cast<uint16_t>(x);
                    pb.y = static_cast<uint16_t>(y);
                    pb.z = static_cast<uint16_t>(z);
                    pb.id = static_cast<uint8_t>(id);
                    pb.skyLight = skyLight[idx];
                    pb.blockLight = blockLight[idx];
                    packedBlocks.push_back(pb);
                }
            }
    
    ChunkHeader header;
    header.magic[0] = 'V'; header.magic[1] = 'O'; header.magic[2] = 'X'; header.magic[3] = 'C';
    header.version = 3; // версия с блочным светом
    header.cx = pos.x;
    header.cz = pos.y;
    header.timestamp = static_cast<uint32_t>(std::time(nullptr));
    header.blockCount = static_cast<uint32_t>(packedBlocks.size());
    header.reserved = 0;
    
    f.write(reinterpret_cast<const char*>(&header), sizeof(header));
    if (!packedBlocks.empty())
        f.write(reinterpret_cast<const char*>(packedBlocks.data()), packedBlocks.size() * sizeof(PackedBlock));
    f.close();
}

std::shared_ptr<ChunkData> loadChunkFromFile(int cx, int cz) {
    auto data = std::make_shared<ChunkData>(cx, cz);
    fs::path filename = getCurrentChunksPath() / ("chunk_" + std::to_string(cx) + "_" + std::to_string(cz) + ".bin");
    std::ifstream f(filename, std::ios::binary);
    if (!f.is_open()) return nullptr;
    
    ChunkHeader header;
    f.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (header.magic[0] != 'V' || header.magic[1] != 'O' || header.magic[2] != 'X' || header.magic[3] != 'C') return nullptr;
    if (header.version != 3) return nullptr; // только версия 3 поддерживает блочный свет
    
    std::fill(data->blocks.begin(), data->blocks.end(), 0);
    std::fill(data->skyLight.begin(), data->skyLight.end(), 0);
    std::fill(data->blockLight.begin(), data->blockLight.end(), 0);
    if (header.blockCount > 0) {
        std::vector<PackedBlock> packedBlocks(header.blockCount);
        f.read(reinterpret_cast<char*>(packedBlocks.data()), header.blockCount * sizeof(PackedBlock));
        for (const auto& pb : packedBlocks) {
            if (pb.x < CHUNK_SIZE_X && pb.y < CHUNK_SIZE_Y && pb.z < CHUNK_SIZE_Z) {
                int idx = (pb.x * CHUNK_SIZE_Y + pb.y) * CHUNK_SIZE_Z + pb.z;
                data->blocks[idx] = pb.id;
                data->skyLight[idx] = pb.skyLight;
                data->blockLight[idx] = pb.blockLight;
            }
        }
    }
    data->valid = true;
    return data;
}

void deleteOldWorld() {
    fs::path currentWorldPath = getCurrentWorldPath();
    if (!currentWorldPath.empty() && fs::exists(currentWorldPath)) {
        fs::remove_all(currentWorldPath);
    }
}

void initWorldNoise() {
    if (currentWorldSeed == 0) {
        currentWorldSeed = generateWorldSeed();
    }
    int seed = currentWorldSeed;

    mountainNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    mountainNoise.SetFrequency(0.0035f);
    mountainNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
    mountainNoise.SetFractalOctaves(3);
    mountainNoise.SetFractalGain(0.42f);
    mountainNoise.SetFractalLacunarity(2.0f);
    mountainNoise.SetSeed(seed + 1);

    riverNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    riverNoise.SetFrequency(0.0075f);
    riverNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
    riverNoise.SetFractalOctaves(2);
    riverNoise.SetSeed(seed + 2);

    biomeNoiseA.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    biomeNoiseA.SetFrequency(0.0048f);
    biomeNoiseA.SetFractalType(FastNoiseLite::FractalType_FBm);
    biomeNoiseA.SetFractalOctaves(2);
    biomeNoiseA.SetSeed(seed + 3);

    biomeNoiseB.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    biomeNoiseB.SetFrequency(0.0048f);
    biomeNoiseB.SetFractalType(FastNoiseLite::FractalType_FBm);
    biomeNoiseB.SetFractalOctaves(2);
    biomeNoiseB.SetSeed(seed + 4);

    detailNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    detailNoise.SetFrequency(0.018f);
    detailNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
    detailNoise.SetFractalOctaves(2);
    detailNoise.SetSeed(seed + 5);

    treeNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    treeNoise.SetFrequency(0.12f);
    treeNoise.SetSeed(seed + 6);

    seaLevelNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    seaLevelNoise.SetFrequency(0.0022f);
    seaLevelNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
    seaLevelNoise.SetFractalOctaves(2);
    seaLevelNoise.SetFractalLacunarity(2.0f);
    seaLevelNoise.SetFractalGain(0.5f);
    seaLevelNoise.SetSeed(seed + 7);

    transitionNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    transitionNoise.SetFrequency(0.0065f);
    transitionNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
    transitionNoise.SetFractalOctaves(2);
    transitionNoise.SetSeed(seed + 8);
}

// ----------------------------------------------------------------------
// НОВАЯ СИСТЕМА ОСВЕЩЕНИЯ (BFS) - ИСПРАВЛЕННАЯ (ДОБАВЛЕНО ОБНОВЛЕНИЕ НЕБЕСНОГО СВЕТА)
// ----------------------------------------------------------------------
const int MAX_LIGHT = 15;

inline bool isAlphaBlock(int blockId) {
    return blockId >= 0 && blockId < 256 && blockHasAlpha[blockId];
}

// Проверка, является ли блок НЕПРОЗРАЧНЫМ (полностью блокирует свет).
// Блоки с alpha-текстурой (стекло, листва и т.п.) пропускают свет как в Minecraft.
bool isOpaque(int blockId) {
    if (blockId == 0) return false;  // воздух
    if (blockId == 5) return false;  // вода
    if (isAlphaBlock(blockId)) return false;
    return true;
}

// Ослабление света при прохождении через блок.
// Alpha-блоки не являются воздухом, но свет через них проходит с минимальной потерей.
int getLightOpacity(int blockId) {
    if (blockId == 0) return 0;
    if (blockId == 5) return 1;
    if (isAlphaBlock(blockId)) return 1;
    return MAX_LIGHT + 1;  // твёрдые блоки полностью блокируют
}

// Глобальный доступ к свету
uint8_t getSkyLightAt(int wx, int wy, int wz);
uint8_t getBlockLightAt(int wx, int wy, int wz);
void setSkyLightAt(int wx, int wy, int wz, uint8_t value);
void setBlockLightAt(int wx, int wy, int wz, uint8_t value);

struct LightNode {
    int x, y, z;
    int sourceX, sourceY, sourceZ;
    int radius;
    uint8_t light;
};

struct LightRegion {
    int minX, maxX;
    int minY, maxY;
    int minZ, maxZ;
};

// Block-light edits are processed over multiple frames so placing a lamp
// cannot monopolize the game thread with a complete BFS traversal.
struct BlockLightChange {
    int x, y, z;
    int oldEmission, newEmission;
};

struct BlockLightRemovalNode {
    int x, y, z;
    uint8_t light;
};

struct BlockLightUpdateJob {
    bool active = false;
    bool removing = true;
    bool hasChanges = false;
    int x = 0, y = 0, z = 0;
    int oldEmission = 0, newEmission = 0;
    LightRegion changedRegion{};
    std::queue<BlockLightRemovalNode> removalQueue;
    std::queue<LightNode> addQueue;
};

struct BlockLightRegionRebuildJob {
    bool active = false;
    int stage = 0; // 0: clear, 1: scan sources, 2: propagate
    LightRegion region{};
    int x = 0, y = 0, z = 0;
    int sourceMinX = 0, sourceMaxX = -1;
    int sourceMinY = 0, sourceMaxY = -1;
    int sourceMinZ = 0, sourceMaxZ = -1;
    bool hasChanges = false;
    std::queue<LightNode> addQueue;
};

std::queue<BlockLightChange> pendingBlockLightChanges;
BlockLightUpdateJob activeBlockLightUpdate;
std::queue<LightRegion> pendingBlockLightRegionRebuilds;
BlockLightRegionRebuildJob activeBlockLightRegionRebuild;

uint8_t computeSphericalBlockLight(int x, int y, int z, int sourceX, int sourceY, int sourceZ, int radius) {
    if (radius <= 0) return 0;

    float dx = static_cast<float>(x - sourceX);
    float dy = static_cast<float>(y - sourceY);
    float dz = static_cast<float>(z - sourceZ);
    float distance = std::sqrt(dx * dx + dy * dy + dz * dz);

    if (distance > static_cast<float>(radius)) return 0;

    float factor = (static_cast<float>(radius) + 1.0f - distance) / (static_cast<float>(radius) + 1.0f);
    factor = glm::clamp(factor, 0.0f, 1.0f);
    return static_cast<uint8_t>(std::round(factor * MAX_LIGHT));
}

bool isInsideLightRegion(const LightRegion& region, int x, int y, int z) {
    return x >= region.minX && x <= region.maxX &&
           y >= region.minY && y <= region.maxY &&
           z >= region.minZ && z <= region.maxZ;
}

void rebuildSkyLightColumnBase(int x, int z) {
    bool blockedAbove = false;
    for (int y = CHUNK_SIZE_Y - 1; y >= 0; --y) {
        int blockId = getBlockAt(x, y, z);
        if (blockedAbove || isOpaque(blockId)) {
            setSkyLightAt(x, y, z, 0);
            if (isOpaque(blockId)) {
                blockedAbove = true;
            }
        } else {
            setSkyLightAt(x, y, z, static_cast<uint8_t>(MAX_LIGHT));
        }
    }
}

void smoothSkyLightColumn(int x, int z) {
    bool blockedAbove = false;

    for (int y = CHUNK_SIZE_Y - 1; y >= 0; --y) {
        int blockId = getBlockAt(x, y, z);
        if (isOpaque(blockId)) {
            blockedAbove = true;
            setSkyLightAt(x, y, z, 0);
            continue;
        }

        if (blockedAbove) {
            continue;
        }

        uint8_t currentLight = getSkyLightAt(x, y, z);
        uint8_t smoothedLight = currentLight;

        uint8_t neighborLight = getSkyLightAt(x + 1, y, z);
        if (neighborLight > 0) {
            smoothedLight = std::max(smoothedLight, static_cast<uint8_t>(neighborLight - 1));
        }

        neighborLight = getSkyLightAt(x - 1, y, z);
        if (neighborLight > 0) {
            smoothedLight = std::max(smoothedLight, static_cast<uint8_t>(neighborLight - 1));
        }

        neighborLight = getSkyLightAt(x, y, z + 1);
        if (neighborLight > 0) {
            smoothedLight = std::max(smoothedLight, static_cast<uint8_t>(neighborLight - 1));
        }

        neighborLight = getSkyLightAt(x, y, z - 1);
        if (neighborLight > 0) {
            smoothedLight = std::max(smoothedLight, static_cast<uint8_t>(neighborLight - 1));
        }

        setSkyLightAt(x, y, z, smoothedLight);
    }
}

void updateSkyLightColumnsAround(int x, int z) {
    const int offsets[5][2] = {
        {0, 0},
        {1, 0},
        {-1, 0},
        {0, 1},
        {0, -1}
    };

    for (int i = 0; i < 5; ++i) {
        rebuildSkyLightColumnBase(x + offsets[i][0], z + offsets[i][1]);
    }

    for (int i = 0; i < 5; ++i) {
        smoothSkyLightColumn(x + offsets[i][0], z + offsets[i][1]);
    }
}

// Глобальная BFS для блочного света
void propagateBlockLightGlobal(std::queue<LightNode>& queue) {
    const int dirs[6][3] = {
        {1,0,0}, {-1,0,0},
        {0,1,0}, {0,-1,0},
        {0,0,1}, {0,0,-1}
    };

    const int MAX_ITERATIONS = 50000;
    int iterations = 0;

    while (!queue.empty() && iterations < MAX_ITERATIONS) {
        iterations++;
        LightNode node = queue.front();
        queue.pop();

        if (node.light <= 1) continue;
        for (int i = 0; i < 6; ++i) {
            int nx = node.x + dirs[i][0];
            int ny = node.y + dirs[i][1];
            int nz = node.z + dirs[i][2];
            
            if (ny < 0 || ny >= CHUNK_SIZE_Y) continue;

            int blockId = getBlockAt(nx, ny, nz);
            int opacity = getLightOpacity(blockId);
            if (opacity > MAX_LIGHT) continue;
            const int attenuation = std::max(1, opacity);
            if (node.light <= attenuation) continue;
            uint8_t current = getBlockLightAt(nx, ny, nz);
            uint8_t newLight = static_cast<uint8_t>(node.light - attenuation);

            if (newLight > current && newLight > 0) {
                setBlockLightAt(nx, ny, nz, newLight);
                queue.push({nx, ny, nz, node.sourceX, node.sourceY, node.sourceZ, node.radius, newLight});
            }
        }
    }
}

// Добавление блочного света
void addBlockLightGlobal(int x, int y, int z, uint8_t light) {
    if (light == 0) return;
    std::queue<LightNode> queue;
    uint8_t sourceLight = std::min<uint8_t>(light, static_cast<uint8_t>(MAX_LIGHT));
    setBlockLightAt(x, y, z, sourceLight);
    queue.push({x, y, z, x, y, z, light, sourceLight});
    propagateBlockLightGlobal(queue);
}

void propagateBlockLightInRegion(std::queue<LightNode>& queue, const LightRegion& region) {
    const int dirs[6][3] = {
        {1,0,0}, {-1,0,0},
        {0,1,0}, {0,-1,0},
        {0,0,1}, {0,0,-1}
    };

    const int MAX_ITERATIONS = 50000;
    int iterations = 0;

    while (!queue.empty() && iterations < MAX_ITERATIONS) {
        iterations++;
        LightNode node = queue.front();
        queue.pop();

        if (node.light <= 1) continue;
        for (int i = 0; i < 6; ++i) {
            int nx = node.x + dirs[i][0];
            int ny = node.y + dirs[i][1];
            int nz = node.z + dirs[i][2];

            if (!isInsideLightRegion(region, nx, ny, nz)) continue;
            if (ny < 0 || ny >= CHUNK_SIZE_Y) continue;

            int blockId = getBlockAt(nx, ny, nz);
            int opacity = getLightOpacity(blockId);
            if (opacity > MAX_LIGHT) continue;
            const int attenuation = std::max(1, opacity);
            if (node.light <= attenuation) continue;
            uint8_t current = getBlockLightAt(nx, ny, nz);
            uint8_t newLight = static_cast<uint8_t>(node.light - attenuation);

            if (newLight > current && newLight > 0) {
                setBlockLightAt(nx, ny, nz, newLight);
                queue.push({nx, ny, nz, node.sourceX, node.sourceY, node.sourceZ, node.radius, newLight});
            }
        }
    }
}

void addBlockLightInRegion(int x, int y, int z, uint8_t radius, const LightRegion& region) {
    if (radius == 0) return;

    std::queue<LightNode> queue;
    if (isInsideLightRegion(region, x, y, z)) {
        uint8_t current = getBlockLightAt(x, y, z);
        uint8_t sourceLight = std::min<uint8_t>(radius, static_cast<uint8_t>(MAX_LIGHT));
        if (sourceLight > current) {
            setBlockLightAt(x, y, z, sourceLight);
        }
    }

    uint8_t sourceLight = std::min<uint8_t>(radius, static_cast<uint8_t>(MAX_LIGHT));
    queue.push({x, y, z, x, y, z, radius, sourceLight});
    propagateBlockLightInRegion(queue, region);
}

void rebuildBlockLightRegion(const LightRegion& rawRegion);
void scheduleBlockLightRegionRebuild(const LightRegion& region);
void updateBlockLightIncremental(int x, int y, int z, int oldEmission, int newEmission);
void rebuildSkyLightRegion(const LightRegion& rawRegion);
void scheduleChunkMeshRebuildRegion(const LightRegion& rawRegion);

// Обновление небесного света при изменении блока
void updateSkyLightAt(int x, int y, int z) {
    LightRegion region;
    region.minX = x - MAX_LIGHT;
    region.maxX = x + MAX_LIGHT;
    region.minY = 0;
    region.maxY = CHUNK_SIZE_Y - 1;
    region.minZ = z - MAX_LIGHT;
    region.maxZ = z + MAX_LIGHT;
    rebuildSkyLightRegion(region);
}

// Обработчик изменения блока - ТЕПЕРЬ ОБНОВЛЯЕТ И НЕБЕСНЫЙ СВЕТ ТОЖЕ
void onBlockChangedGlobal(int x, int y, int z, bool updateSkyLight, bool rebuildBlockLight) {
    if (updateSkyLight) {
        updateSkyLightAt(x, y, z);
    }

    LightRegion region;
    region.minX = x - maxBlockLightRadius;
    region.maxX = x + maxBlockLightRadius;
    region.minY = std::max(0, y - maxBlockLightRadius);
    region.maxY = std::min(CHUNK_SIZE_Y - 1, y + maxBlockLightRadius);
    region.minZ = z - maxBlockLightRadius;
    region.maxZ = z + maxBlockLightRadius;
    if (rebuildBlockLight) {
        // Defer region clearing, source scanning and propagation across frames.
        // Affected meshes are scheduled when the queued rebuild is complete.
        scheduleBlockLightRegionRebuild(region);
        return;
    }

    LightRegion meshRegion;
    const bool includeBlockLightRadius = rebuildBlockLight;
    meshRegion.minX = updateSkyLight ? std::min(x - MAX_LIGHT, region.minX) : (includeBlockLightRadius ? region.minX : x);
    meshRegion.maxX = updateSkyLight ? std::max(x + MAX_LIGHT, region.maxX) : (includeBlockLightRadius ? region.maxX : x);
    meshRegion.minY = 0;
    meshRegion.maxY = CHUNK_SIZE_Y - 1;
    meshRegion.minZ = updateSkyLight ? std::min(z - MAX_LIGHT, region.minZ) : (includeBlockLightRadius ? region.minZ : z);
    meshRegion.maxZ = updateSkyLight ? std::max(z + MAX_LIGHT, region.maxZ) : (includeBlockLightRadius ? region.maxZ : z);
    scheduleChunkMeshRebuildRegion(meshRegion);
}

void rebuildBlockLightAroundChunk(int cx, int cz) {
    LightRegion region;
    region.minX = cx * CHUNK_SIZE_X - maxBlockLightRadius;
    region.maxX = (cx + 1) * CHUNK_SIZE_X - 1 + maxBlockLightRadius;
    region.minY = 0;
    region.maxY = CHUNK_SIZE_Y - 1;
    region.minZ = cz * CHUNK_SIZE_Z - maxBlockLightRadius;
    region.maxZ = (cz + 1) * CHUNK_SIZE_Z - 1 + maxBlockLightRadius;
    rebuildBlockLightRegion(region);
}

// Небесный свет: BFS после вертикального прохода (для генерации чанков)
void floodSkyLight(std::queue<LightNode>& queue) {
    while (!queue.empty()) {
        queue.pop();
    }
}

void smoothSkyLightHorizontally(ChunkData& chunk) {
    const std::vector<uint8_t> baseSkyLight = chunk.skyLight;

    for (int x = 0; x < CHUNK_SIZE_X; ++x) {
        for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
            bool blockedAbove = false;

            for (int y = CHUNK_SIZE_Y - 1; y >= 0; --y) {
                int idx = (x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z;

                if (isOpaque(chunk.blocks[idx])) {
                    blockedAbove = true;
                    chunk.skyLight[idx] = 0;
                    continue;
                }

                if (blockedAbove) {
                    chunk.skyLight[idx] = baseSkyLight[idx];
                    continue;
                }

                uint8_t currentLight = baseSkyLight[idx];
                uint8_t smoothedLight = currentLight;

                if (x + 1 < CHUNK_SIZE_X) {
                    int nidx = ((x + 1) * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z;
                    uint8_t neighborLight = baseSkyLight[nidx];
                    if (neighborLight > 0) {
                        smoothedLight = std::max(smoothedLight, static_cast<uint8_t>(neighborLight - 1));
                    }
                }

                if (x - 1 >= 0) {
                    int nidx = ((x - 1) * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z;
                    uint8_t neighborLight = baseSkyLight[nidx];
                    if (neighborLight > 0) {
                        smoothedLight = std::max(smoothedLight, static_cast<uint8_t>(neighborLight - 1));
                    }
                }

                if (z + 1 < CHUNK_SIZE_Z) {
                    int nidx = (x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + (z + 1);
                    uint8_t neighborLight = baseSkyLight[nidx];
                    if (neighborLight > 0) {
                        smoothedLight = std::max(smoothedLight, static_cast<uint8_t>(neighborLight - 1));
                    }
                }

                if (z - 1 >= 0) {
                    int nidx = (x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + (z - 1);
                    uint8_t neighborLight = baseSkyLight[nidx];
                    if (neighborLight > 0) {
                        smoothedLight = std::max(smoothedLight, static_cast<uint8_t>(neighborLight - 1));
                    }
                }

                chunk.skyLight[idx] = smoothedLight;
            }
        }
    }
}

// ----------------------------------------------------------------------
// Генерация мира с освещением
// ----------------------------------------------------------------------
float getHeightAt(int wx, int wz, float& outBiomeA, float& outBiomeB, float& outWaterLevel) {
    outBiomeA = biomeNoiseA.GetNoise(static_cast<float>(wx), static_cast<float>(wz));
    outBiomeB = biomeNoiseB.GetNoise(static_cast<float>(wx), static_cast<float>(wz));

    constexpr float BASE_SEA_LEVEL = 62.0f;
    float seaNoise = seaLevelNoise.GetNoise(static_cast<float>(wx), static_cast<float>(wz));
    outWaterLevel = glm::clamp(BASE_SEA_LEVEL + seaNoise * 0.8f, 61.0f, 63.0f);

    float continent = mountainNoise.GetNoise(static_cast<float>(wx) * 0.45f, static_cast<float>(wz) * 0.45f);
    float broadHills = transitionNoise.GetNoise(static_cast<float>(wx), static_cast<float>(wz));
    float rollingDetail = detailNoise.GetNoise(static_cast<float>(wx), static_cast<float>(wz));

    // Minecraft 1.7.x-like terrain: broad rolling land first, rare mountains second.
    // Avoid high-frequency spikes so columns stay continuous and do not create
    // unnatural gaps between terrain layers.
    float height = 64.0f;
    height += continent * 14.0f;
    height += broadHills * 10.0f;
    height += rollingDetail * 2.25f;

    float mountainMask = glm::smoothstep(0.58f, 0.86f, continent);
    if (mountainMask > 0.0f) {
        float ridge = glm::max(0.0f, mountainNoise.GetNoise(static_cast<float>(wx) * 0.9f + 211.0f,
                                                            static_cast<float>(wz) * 0.9f - 97.0f));
        height += mountainMask * (18.0f + ridge * 20.0f);
    }

    float river = std::abs(riverNoise.GetNoise(static_cast<float>(wx), static_cast<float>(wz)));
    float riverMask = 1.0f - glm::smoothstep(0.045f, 0.165f, river);
    if (riverMask > 0.0f) {
        const float riverBed = outWaterLevel - 2.2f;
        height = glm::mix(height, riverBed, riverMask * 0.68f);
    }

    const float minH = 4.0f;
    const float maxH = CHUNK_SIZE_Y - 16.0f;
    return glm::clamp(height, minH, maxH);
}

enum BiomeId {
    BIOME_PLAINS = 0,
    BIOME_FOREST = 1,
    BIOME_MOUNTAINS = 2,
    BIOME_RIVER = 3,
    BIOME_OCEAN = 4,
    BIOME_DEEP_OCEAN = 5,
    BIOME_BEACH = 6,
    BIOME_STONY_PEAKS = 7,
    BIOME_DESERT = 8
};

int getBiome(float biomeA, float biomeB, float height, float waterLevel) {
    float depth = waterLevel - height;

    if (depth > 0.2f && depth < 5.0f) return BIOME_RIVER;
    if (depth > 7.0f) return BIOME_DEEP_OCEAN;
    if (depth > 1.5f) return BIOME_OCEAN;
    if (std::abs(height - waterLevel) < 1.2f) return BIOME_BEACH;

    if (height > waterLevel + 58.0f) return BIOME_STONY_PEAKS;
    if (height > waterLevel + 34.0f) return BIOME_MOUNTAINS;
    if (biomeA > 0.5f) return BIOME_FOREST;
    if (biomeB < -0.3f) return BIOME_DESERT;
    return BIOME_PLAINS;
}

bool isTreeNearby(int lx, int lz, int surfaceY, const std::vector<int>& blocks) {
    for (int dx = -3; dx <= 3; ++dx)
        for (int dz = -3; dz <= 3; ++dz) {
            int x = lx + dx, z = lz + dz;
            if (x < 0 || x >= CHUNK_SIZE_X || z < 0 || z >= CHUNK_SIZE_Z) continue;
            for (int y = std::max(0, surfaceY - 1); y <= std::min(CHUNK_SIZE_Y - 1, surfaceY + 7); ++y) {
                if (y >= CHUNK_SIZE_Y) continue;
                int blockId = blocks[(x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z];
                if (blockId == 6 || blockId == 7) return true;
            }
        }
    return false;
}

void addTree(int cx, int cz, int lx, int lz, int surfaceY, std::vector<int>& blocks, float treeThreshold = 0.65f) {
    int worldX = cx * CHUNK_SIZE_X + lx, worldZ = cz * CHUNK_SIZE_Z + lz;
    float treeRand = treeNoise.GetNoise((float)worldX, (float)worldZ);
    if (treeRand < treeThreshold) return;

    // Дерево должно целиком помещаться в чанке, иначе на границе крона обрежется.
    constexpr int TREE_EDGE_MARGIN = 2;
    if (lx < TREE_EDGE_MARGIN || lx >= CHUNK_SIZE_X - TREE_EDGE_MARGIN ||
        lz < TREE_EDGE_MARGIN || lz >= CHUNK_SIZE_Z - TREE_EDGE_MARGIN) {
        return;
    }

    if (isTreeNearby(lx, lz, surfaceY, blocks)) return;

    const int trunkHeight = 6;
    const int topY = surfaceY + trunkHeight;

    auto setBlock = [&](int x, int y, int z, int type) {
        if (x < 0 || x >= CHUNK_SIZE_X || z < 0 || z >= CHUNK_SIZE_Z || y < 0 || y >= CHUNK_SIZE_Y) return;
        int idx = (x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z;
        if (blocks[idx] == 0) blocks[idx] = type;
    };

    if (topY + 2 >= CHUNK_SIZE_Y) return;

    auto getBlock = [&](int x, int y, int z) -> int {
        if (x < 0 || x >= CHUNK_SIZE_X || z < 0 || z >= CHUNK_SIZE_Z || y < 0 || y >= CHUNK_SIZE_Y) return BLOCK_UNKNOWN;
        return blocks[(x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z];
    };

    // Дереву нужна относительно ровная площадка, иначе оно уходит в склон.
    for (int dx = -2; dx <= 2; ++dx) {
        for (int dz = -2; dz <= 2; ++dz) {
            int groundBlock = getBlock(lx + dx, surfaceY, lz + dz);
            int aboveBlock = getBlock(lx + dx, surfaceY + 1, lz + dz);
            if (groundBlock == BLOCK_UNKNOWN || aboveBlock == BLOCK_UNKNOWN) return;
            if (std::abs(dx) <= 1 && std::abs(dz) <= 1 && groundBlock == 0) return;
            if (aboveBlock != 0) return;
        }
    }

    // Проверяем, что весь объём ствола и кроны свободен.
    for (int y = surfaceY + 1; y <= topY + 1; ++y) {
        int radius = 0;
        if (y == topY || y == topY - 1) radius = 1;
        else if (y == topY - 2 || y == topY - 3) radius = 2;

        for (int dx = -radius; dx <= radius; ++dx) {
            for (int dz = -radius; dz <= radius; ++dz) {
                if (dx == 0 && dz == 0 && y <= topY) continue;
                if (getBlock(lx + dx, y, lz + dz) != 0) return;
            }
        }
    }

    for (int h = 1; h <= trunkHeight; ++h) {
        int y = surfaceY + h;
        int idx = (lx * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + lz;
        if (blocks[idx] == 0) blocks[idx] = 6;
    }

    auto addLeafSquare = [&](int y, int radius) {
        if (y < 0 || y >= CHUNK_SIZE_Y) return;
        for (int dx = -radius; dx <= radius; ++dx) {
            for (int dz = -radius; dz <= radius; ++dz) {
                if (dx == 0 && dz == 0) continue;
                setBlock(lx + dx, y, lz + dz, 7);
            }
        }
    };

    setBlock(lx, topY + 1, lz, 7);

    setBlock(lx + 1, topY, lz, 7);
    setBlock(lx - 1, topY, lz, 7);
    setBlock(lx, topY, lz + 1, 7);
    setBlock(lx, topY, lz - 1, 7);

    setBlock(lx + 1, topY - 1, lz, 7);
    setBlock(lx - 1, topY - 1, lz, 7);
    setBlock(lx, topY - 1, lz + 1, 7);
    setBlock(lx, topY - 1, lz - 1, 7);

    addLeafSquare(topY - 2, 2);
    addLeafSquare(topY - 3, 2);
}

struct ColumnInfo { float height, biomeA, biomeB, waterLevel; int biome; };

std::shared_ptr<ChunkData> generateChunk(int cx, int cz) {
    auto data = std::make_shared<ChunkData>(cx, cz);
    ColumnInfo columns[CHUNK_SIZE_X][CHUNK_SIZE_Z];
    for (int x = 0; x < CHUNK_SIZE_X; ++x)
        for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
            int worldX = cx * CHUNK_SIZE_X + x, worldZ = cz * CHUNK_SIZE_Z + z;
            float biomeA, biomeB, water;
            float landHeight = getHeightAt(worldX, worldZ, biomeA, biomeB, water);
            int waterSurfaceY = (int)water, surfaceY = (int)landHeight;
            surfaceY = std::clamp(surfaceY, 0, CHUNK_SIZE_Y - 1);
            waterSurfaceY = std::clamp(waterSurfaceY, 0, CHUNK_SIZE_Y - 1);
            int biome = getBiome(biomeA, biomeB, surfaceY, waterSurfaceY);
            columns[x][z] = {landHeight, biomeA, biomeB, water, biome};
        }
    
    for (int x = 0; x < CHUNK_SIZE_X; ++x)
        for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
            const auto& col = columns[x][z];
            int surfaceY = (int)col.height, waterSurfaceY = (int)col.waterLevel, biome = col.biome;
            for (int y = 0; y < CHUNK_SIZE_Y; ++y) {
                int blockId = 0;
                if (biome == BIOME_RIVER || biome == BIOME_OCEAN || biome == BIOME_DEEP_OCEAN) {
                    if (y == surfaceY) blockId = (biome == BIOME_DEEP_OCEAN) ? 3 : 4;
                    else if (y > surfaceY && y <= waterSurfaceY) blockId = 5;
                    else if (y < surfaceY) blockId = (y > surfaceY - 4) ? 4 : 3;
                } else if (biome == BIOME_BEACH) {
                    if (y == surfaceY) blockId = 4;
                    else if (y < surfaceY) blockId = (y > surfaceY - 3) ? 4 : 3;
                } else {
                    if (y == surfaceY) {
                        if (biome == BIOME_MOUNTAINS || biome == BIOME_STONY_PEAKS) blockId = 3;
                        else if (biome == BIOME_DESERT) blockId = 4;
                        else blockId = 1;
                    } else if (y > surfaceY - 4 && y < surfaceY) {
                        if (biome == BIOME_MOUNTAINS || biome == BIOME_STONY_PEAKS) blockId = 3;
                        else if (biome == BIOME_DESERT) blockId = 4;
                        else blockId = 2;
                    } else if (y < surfaceY - 4) blockId = 3;
                }
                data->blocks[(x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z] = blockId;
            }
        }
    
    for (int x = 0; x < CHUNK_SIZE_X; ++x)
        for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
            const auto& col = columns[x][z];
            float landHeight = col.height, waterLevel = col.waterLevel;
            int surfaceY = (int)landHeight;
            bool hasWaterNeighbor = false;
            for (int dx = -1; dx <= 1 && !hasWaterNeighbor; ++dx)
                for (int dz = -1; dz <= 1; ++dz) {
                    if (dx == 0 && dz == 0) continue;
                    int nx = x + dx, nz = z + dz;
                    if (nx >= 0 && nx < CHUNK_SIZE_X && nz >= 0 && nz < CHUNK_SIZE_Z)
                        if (columns[nx][nz].height <= columns[nx][nz].waterLevel)
                            { hasWaterNeighbor = true; break; }
                }
            if (hasWaterNeighbor && (col.biome == BIOME_BEACH || col.biome == BIOME_RIVER ||
                                      col.biome == BIOME_OCEAN || col.biome == BIOME_DEEP_OCEAN) &&
                landHeight > waterLevel && landHeight - waterLevel < 4.0f) {
                int idx = (x * CHUNK_SIZE_Y + surfaceY) * CHUNK_SIZE_Z + z;
                if (data->blocks[idx] == 1 || data->blocks[idx] == 2) data->blocks[idx] = 4;
            }
        }
    
    // ----- НАЧАЛЬНАЯ УСТАНОВКА ОСВЕЩЕНИЯ (только вертикальный проход) -----
    // 1. Вертикальный проход небесного света
    for (int x = 0; x < CHUNK_SIZE_X; ++x)
        for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
            const auto& col = columns[x][z];
            int surfaceY = (int)col.height;
            int waterSurfaceY = (int)col.waterLevel;
            int biome = col.biome;
            if ((biome == BIOME_PLAINS || biome == BIOME_FOREST) && surfaceY > waterSurfaceY + 2) {
                float treeThreshold = (biome == BIOME_FOREST) ? 0.42f : 0.82f;
                addTree(cx, cz, x, z, surfaceY, data->blocks, treeThreshold);
            }
        }

    for (int x = 0; x < CHUNK_SIZE_X; ++x) {
        for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
            bool blockedAbove = false;
            for (int y = CHUNK_SIZE_Y - 1; y >= 0; --y) {
                int idx = (x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z;
                if (blockedAbove || isOpaque(data->blocks[idx])) {
                    data->skyLight[idx] = 0;
                    if (isOpaque(data->blocks[idx])) {
                        blockedAbove = true;
                    }
                } else {
                    data->skyLight[idx] = MAX_LIGHT;
                }
            }
        }
    }

    smoothSkyLightHorizontally(*data);

    // 2. Источники блочного света записываем, но BFS не запускаем
    for (int x = 0; x < CHUNK_SIZE_X; ++x) {
        for (int y = 0; y < CHUNK_SIZE_Y; ++y) {
            for (int z = 0; z < CHUNK_SIZE_Z; ++z) {
                int idx = (x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z;
                int blockId = data->blocks[idx];
                int emission = (blockId >= 0 && blockId < 256) ? blockLightEmission[blockId] : 0;
                if (emission > 0) {
                    data->blockLight[idx] = emission;
                }
            }
        }
    }

    data->valid = true;
    return data;
}

// ----------------------------------------------------------------------
// Фоновые задачи
// ----------------------------------------------------------------------
std::mutex chunkMutex;
std::unordered_map<glm::ivec2, std::shared_ptr<ChunkData>, hash_ivec2> pendingData;
std::unordered_set<glm::ivec2, hash_ivec2> pendingLoad;
std::unordered_set<glm::ivec2, hash_ivec2> pendingGen;
std::atomic<bool> workerRunning(true);
std::atomic<bool> fastChunkLoadingMode(false);
std::thread workerThread;

void workerFunction() {
    while (workerRunning) {
        int processed = 0;
        {
            std::unique_lock<std::mutex> lock(chunkMutex);
            if (!pendingLoad.empty()) {
                glm::ivec2 pos = *pendingLoad.begin(); pendingLoad.erase(pos);
                lock.unlock();
                auto data = loadChunkFromFile(pos.x, pos.y);
                lock.lock();
                if (data) pendingData[pos] = data;
                else pendingGen.insert(pos);
                processed++;
            }
        }
        {
            std::unique_lock<std::mutex> lock(chunkMutex);
            const int maxProcessedPerTick = fastChunkLoadingMode ? 64 : 20;
            while (!pendingGen.empty() && processed < maxProcessedPerTick) {
                glm::ivec2 pos = *pendingGen.begin(); pendingGen.erase(pos);
                lock.unlock();
                auto data = generateChunk(pos.x, pos.y);
                lock.lock();
                pendingData[pos] = data;
                processed++;
            }
        }
        if (processed == 0) {
            const int idleSleepMs = fastChunkLoadingMode ? 1 : 30;
            std::this_thread::sleep_for(std::chrono::milliseconds(idleSleepMs));
        }
    }
}

// ----------------------------------------------------------------------
// Шейдерные переменные
// ----------------------------------------------------------------------
unsigned int shaderProgram, reticleProgram, reticleVAO;
unsigned int cloudTexture = 0, cloudVAO = 0, cloudVBO = 0;
unsigned int rainTexture = 0, rainVAO = 0, rainVBO = 0;
unsigned int sunTexture = 0, moonPhasesTexture = 0, celestialVAO = 0, celestialVBO = 0;
unsigned int starProgram = 0, starVAO = 0, starVBO = 0;
unsigned int skyGlowProgram = 0, skyGlowVAO = 0, skyGlowVBO = 0;
int currentMoonPhase = 0;
bool moonWasBelowWorld = false;
bool isRaining = false;
FastNoiseLite starDistributionNoise;
FastNoiseLite starTwinkleNoise;

struct StarPoint {
    glm::vec3 direction;
    float brightness;
    float size;
    float twinkleSeed;
};

std::vector<StarPoint> starPoints;
std::vector<float> starVertexData;
int u_time_location, u_isWater_location, u_isRain_location, u_sunDir_location, u_sunIntensity_location, u_ambientBase_location, u_useBiomeTint_location, u_guiBiomeTint_location;

struct Chunk;
std::unordered_map<glm::ivec2, Chunk, hash_ivec2> loadedChunks;
static glm::vec3 lastCameraPosForWaterSort(0.0f);
static glm::vec3 lastCameraPosForAlphaSort(0.0f);
static std::vector<Chunk*> waterChunksCache;
static std::vector<Chunk*> alphaChunksCache;
static bool waterChunksCacheValid = false;
static bool alphaChunksCacheValid = false;
static std::queue<glm::ivec2> pendingBlockLightRebuildChunks;
static std::unordered_set<glm::ivec2, hash_ivec2> queuedBlockLightRebuildChunks;
static std::queue<glm::ivec2> pendingLightMeshRebuildChunks;
static std::unordered_set<glm::ivec2, hash_ivec2> queuedLightMeshRebuildChunks;
static std::queue<glm::ivec2> pendingInteractionMeshRebuildChunks;
static std::unordered_set<glm::ivec2, hash_ivec2> queuedInteractionMeshRebuildChunks;
static double lastInteractionMeshRebuildTime = 0.0;
static std::queue<glm::ivec2> pendingSkyLightColumnUpdates;
static std::unordered_set<glm::ivec2, hash_ivec2> queuedSkyLightColumnUpdates;
static Chunk* lastChunkForMesh = nullptr;
static glm::ivec2 lastChunkCoordsForMesh(0,0);

static GLint u_modelLoc = -1, u_viewLoc = -1, u_projLoc = -1;

void scheduleSkyLightColumnAsync(int x, int z) {
    glm::ivec2 column(x, z);
    if (queuedSkyLightColumnUpdates.insert(column).second) {
        pendingSkyLightColumnUpdates.push(column);
    }
}

void scheduleSkyLightColumnsAroundAsync(int x, int z) {
    const int offsets[5][2] = {
        {0, 0},
        {1, 0},
        {-1, 0},
        {0, 1},
        {0, -1}
    };

    for (int i = 0; i < 5; ++i) {
        scheduleSkyLightColumnAsync(x + offsets[i][0], z + offsets[i][1]);
    }
}

void processPendingSkyLightColumnUpdates(int maxColumnsPerFrame) {
    auto floorDiv = [](int value, int divisor) {
        return (value >= 0) ? value / divisor : (value - divisor + 1) / divisor;
    };

    int processed = 0;
    while (processed < maxColumnsPerFrame && !pendingSkyLightColumnUpdates.empty()) {
        glm::ivec2 column = pendingSkyLightColumnUpdates.front();
        pendingSkyLightColumnUpdates.pop();
        queuedSkyLightColumnUpdates.erase(column);

        rebuildSkyLightColumnBase(column.x, column.y);
        smoothSkyLightColumn(column.x, column.y);

        glm::ivec2 chunkPos(floorDiv(column.x, CHUNK_SIZE_X), floorDiv(column.y, CHUNK_SIZE_Z));
        if (queuedLightMeshRebuildChunks.insert(chunkPos).second) {
            pendingLightMeshRebuildChunks.push(chunkPos);
        }
        ++processed;
    }
}

constexpr float DAY_DURATION_SECONDS = 60.0f;
constexpr float NIGHT_DURATION_SECONDS = 60.0f;
constexpr float FULL_CYCLE_SECONDS = DAY_DURATION_SECONDS + NIGHT_DURATION_SECONDS;

#if 0
void handleLanguageMenuClick(GLFWwindow* window, int button) {
    if (button != GLFW_MOUSE_BUTTON_LEFT) return;
    
    double mx, my;
    glfwGetCursorPos(window, &mx, &my);
    
    // Только кнопка Done (индекс 0)
    if (mx >= languageButtons[0].absX && mx <= languageButtons[0].absX + languageButtons[0].absW &&
        my >= languageButtons[0].absY && my <= languageButtons[0].absY + languageButtons[0].absH) {
        currentState = GameState::MAIN_MENU;
    }
}

void renderLanguageMenu(int screenW, int screenH) {
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    if (menuBackgroundLightTexture || menuBackgroundTexture)
        drawTiledBackground(menuBackgroundLightTexture != 0 ? menuBackgroundLightTexture : menuBackgroundTexture, screenW, screenH);
    
    drawMinecraftTextCentered("Language", screenW * 0.5f, 120.0f, 3.0f, screenW, screenH, glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
    
    // Только кнопка Done
    int i = 0;
    unsigned int tex = menuButtonTexture;
    const bool hovered = isMouseOverButton(languageButtons[i], mouseX, mouseY);
    if (menuButtonHighlightTexture && hovered) {
        tex = menuButtonHighlightTexture;
    }
    drawRectangle(languageButtons[i].absX, languageButtons[i].absY, 
                  languageButtons[i].absW, languageButtons[i].absH, tex, screenW, screenH);
    
    drawMinecraftTextCentered(
        languageButtons[i].label,
        languageButtons[i].absX + languageButtons[i].absW * 0.5f,
        languageButtons[i].absY + languageButtons[i].absH * 0.52f,
        fitMinecraftTextScale(languageButtons[i].label, languageButtons[i].absW, languageButtons[i].absH),
        screenW,
        screenH,
        getMenuTextColor(hovered)
    );

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}
#endif




// ----------------------------------------------------------------------
// UI (меню и HUD) – без изменений
// ----------------------------------------------------------------------
unsigned int uiShaderProgram;
unsigned int uiVAO, uiVBO, uiEBO;
unsigned int fontVAO = 0, fontVBO = 0, fontEBO = 0;
unsigned int menuBackgroundTexture = 0, menuBackgroundLightTexture = 0, menuBackgroundDarkTexture = 0;
unsigned int menuButtonTexture = 0, menuButtonHighlightTexture = 0, menuPhotoTexture = 0; unsigned int menuButtonDisabledTexture = 0;
unsigned int hotbarTexture = 0, heartFullTexture = 0, heartHalfTexture = 0, hotbarSelTexture = 0, heartContTexture = 0;
unsigned int foodFullTexture = 0, foodHalfTexture = 0, foodEmptyTexture = 0;
unsigned int minecraftAsciiTexture = 0;
unsigned int languageButtonTexture = 0;
unsigned int inventoryTexture = 0;
unsigned int inventoryScrollerTexture = 0;
unsigned int inventoryScrollerDisabledTexture = 0;
std::unordered_map<int, unsigned int> minecraftFontPages;
std::unordered_map<int, std::array<uint8_t, 256>> minecraftFontPageWidths;

unsigned int dimShaderProgram;
unsigned int dimVAO;

int currentHotbarSlot = 0;
int inventoryScrollRow = 0;
constexpr int MAIN_MENU_BUTTON_COUNT = 6;
constexpr int WORLD_SELECT_BUTTON_COUNT = 6;
constexpr int DELETE_CONFIRM_BUTTON_COUNT = 2;
constexpr int LANGUAGE_BUTTON_COUNT = 1;
constexpr int OPTIONS_ROW1_BUTTON_COUNT = 4;
constexpr int OPTIONS_ROW2_BUTTON_COUNT = 5;
struct Button {
    float relX = 0.0f, relY = 0.0f, relW = 0.0f, relH = 0.0f;
    float absX = 0.0f, absY = 0.0f, absW = 0.0f, absH = 0.0f;
    bool clicked = false;
    const char* label = "";

    void updateAbsolute(int screenW, int screenH) {
        absW = relW * screenW;
        absH = relH * screenH;
        absX = relX * screenW - absW * 0.5f;
        absY = relY * screenH - absH * 0.5f;
    }

    void setAbsolute(float x, float y, float w, float h, const char* text = nullptr) {
        absX = x; absY = y; absW = w; absH = h;
        if (text) label = text;
    }
};

enum class UILanguage {
    English,
    Russian,
    Japanese
};

struct MenuListEntry {
    std::string title;
    std::string subtitle;
    std::string detail;
};

struct MenuListState {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    float rowHeight = 72.0f;
    float scroll = 0.0f;
    int selectedIndex = -1;
    int currentIndex = -1;
    int hoveredIndex = -1;
    int lastClickedIndex = -1;
    double lastClickTime = 0.0;
};

UILanguage currentLanguage = UILanguage::English;
std::vector<MenuListEntry> worldMenuEntries;
std::vector<MenuListEntry> languageMenuEntries;
MenuListState worldListState;
MenuListState languageListState;

void updateUILabels();
void refreshWorldMenuEntries();
bool deleteSelectedWorld() {
    if (worldListState.selectedIndex < 0 ||
        worldListState.selectedIndex >= static_cast<int>(availableWorlds.size())) {
        return false;
    }

    const std::string folderName = availableWorlds[worldListState.selectedIndex].folderName;
    fs::path worldPath = getWorldPath(folderName);
    if (worldPath.empty() || !fs::exists(worldPath)) return false;

    std::error_code ec;
    fs::remove_all(worldPath, ec);
    if (ec) return false;

    if (currentWorldFolderName == folderName) {
        currentWorldFolderName.clear();
        currentWorldDisplayName.clear();
        currentWorldSeed = 0;
    }
    if (selectedWorldFolderName == folderName) {
        selectedWorldFolderName.clear();
    }

    refreshWorldMenuEntries();
    return true;
}

void refreshLanguageMenuEntries();
void applyLanguageSelection(int index);

Button languageButtons[LANGUAGE_BUTTON_COUNT];
Button optionsRow1Buttons[OPTIONS_ROW1_BUTTON_COUNT];
Button optionsRow2Buttons[OPTIONS_ROW2_BUTTON_COUNT];
Button optionsDifficultyButton;
Button optionsDoneButton;
void initLanguageMenu() {
    languageButtons[0] = {0.5f, 0.9f, 0.2025f, 0.0486f, 0,0,0,0, false, "Done"};
    updateUILabels();
    refreshLanguageMenuEntries();
    refreshWorldMenuEntries();
}
Button buttons[MAIN_MENU_BUTTON_COUNT] = {
    {0.5f, 0.49f, 0.36f, 0.074f, 0,0,0,0, false, "Singleplayer"},
    {0.5f, 0.575f, 0.36f, 0.074f, 0,0,0,0, false, "Multiplayer"},
    {0.5f, 0.66f, 0.36f, 0.074f, 0,0,0,0, false, "Mods and Resource Packs"},
    {0.41f, 0.79f, 0.175f, 0.074f, 0,0,0,0, false, "Options"},
    {0.59f, 0.79f, 0.175f, 0.074f, 0,0,0,0, false, "Quit"},
    {0.29f, 0.79f, 0.0410f, 0.071f, 0,0,0,0, false, ""}
};
Button worldButtons[WORLD_SELECT_BUTTON_COUNT] = {
    {0.39f, 0.875f, 0.2025f, 0.0486f, 0,0,0,0, false, "Play Selected World"},
    {0.337f, 0.936f, 0.0972f, 0.0486f, 0,0,0,0, false, "Rename"},
    {0.443f, 0.936f, 0.0972f, 0.0486f, 0,0,0,0, false, "Delete"},
    {0.61f, 0.875f, 0.2025f, 0.0486f, 0,0,0,0, false, "Create New World"},
    {0.557f, 0.936f, 0.0972f, 0.0486f, 0,0,0,0, false, "Re-Create"},
    {0.663f, 0.936f, 0.0972f, 0.0486f, 0,0,0,0, false, "Cancel"}
};
Button pauseResumeButton = {0.5f, 0.45f, 0.4f, 0.08f, 0,0,0,0, false, "Resume"};
Button pauseExitButton   = {0.5f, 0.55f, 0.4f, 0.08f, 0,0,0,0, false, "Exit to Menu"};
Button deleteConfirmButtons[DELETE_CONFIRM_BUTTON_COUNT] = {
    {0.39f, 0.62f, 0.2025f, 0.0486f, 0,0,0,0, false, "yes"},
    {0.61f, 0.62f, 0.2025f, 0.0486f, 0,0,0,0, false, "no"}
};

float photoRelX = 0.5f, photoRelY = 0.23f, photoRelW = 0.46f, photoRelH = 0.18f;
float photoAbsX, photoAbsY, photoAbsW, photoAbsH;

const char* uiVertexShaderSrc = R"(
#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aTexCoord;
out vec2 TexCoord;
uniform mat4 projection;
uniform mat4 model;
void main() {
    gl_Position = projection * model * vec4(aPos, 0.0, 1.0);
    TexCoord = aTexCoord;
}
)";

const char* uiFragmentShaderSrc = R"(
#version 330 core
in vec2 TexCoord;
out vec4 FragColor;
uniform sampler2D uTexture;
uniform vec4 uColor = vec4(1.0);
uniform bool uUseTexture = true;

void main() {
    if (uUseTexture) {
        FragColor = texture(uTexture, TexCoord) * uColor;
    } else {
        FragColor = uColor;
    }
}
)";

const char* dimVertexShaderSrc = R"(
#version 330 core
layout (location = 0) in vec2 aPos;
void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

const char* dimFragmentShaderSrc = R"(
#version 330 core
out vec4 FragColor;
uniform vec4 uColor;
void main() {
    FragColor = uColor;
}
)";

// Добавьте эти структуры и функции в ваш код

// Структура для слайдера


// Текстуры для слайдера
unsigned int sliderTrackTexture = 0;
unsigned int sliderThumbTexture = 0;
std::vector<Slider> optionsSliders;
constexpr float OPTIONS_UI_SCALE = 1.3f;
constexpr float OPTIONS_BUTTON_W = 430.0f * OPTIONS_UI_SCALE;
constexpr float OPTIONS_BUTTON_H = 58.0f * OPTIONS_UI_SCALE;
constexpr float OPTIONS_SLIDER_TRACK_W = OPTIONS_BUTTON_W;
constexpr float OPTIONS_SLIDER_TRACK_H = OPTIONS_BUTTON_H;
constexpr float OPTIONS_SLIDER_THUMB_W = 16.0f * OPTIONS_UI_SCALE * 1.1f;
constexpr float OPTIONS_SLIDER_THUMB_H = OPTIONS_BUTTON_H;

// Загрузка текстур слайдера
void loadSliderTextures() {
    sliderTrackTexture = loadUITexture("textures/slider_track.png");
    sliderThumbTexture = loadUITexture("textures/slider_thumb.png");
}

// Функция для обновления позиций слайдера
void updateSliderPosition(Slider& slider, int screenW, int screenH) {
    slider.absW = slider.relW * screenW;
    slider.absH = slider.relH * screenH;
    slider.absX = slider.relX * screenW - slider.absW / 2;
    slider.absY = slider.relY * screenH - slider.absH / 2;
}

// Функция для обновления позиций нескольких слайдеров
void updateSliderPositions(std::vector<Slider>& sliders, int screenW, int screenH) {
    for (auto& slider : sliders) {
        updateSliderPosition(slider, screenW, screenH);
    }
}

// Форматирование значения слайдера в строку
std::string formatSliderValue(float value, int decimalPlaces) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(decimalPlaces) << value;
    return ss.str();
}

// Проверка, находится ли мышь над слайдером
bool isMouseOverSlider(const Slider& slider, double mouseX, double mouseY) {
    const float trackX = slider.absX + (slider.absW - OPTIONS_SLIDER_TRACK_W) * 0.5f;
    const float trackY = slider.absY + (slider.absH - OPTIONS_SLIDER_TRACK_H) * 0.5f;
    return mouseX >= trackX && mouseX <= trackX + OPTIONS_SLIDER_TRACK_W &&
           mouseY >= trackY && mouseY <= trackY + OPTIONS_SLIDER_TRACK_H;
}

// Отрисовка слайдера
void drawSlider(const Slider& slider, int screenW, int screenH) {
    if (!sliderTrackTexture || !sliderThumbTexture) return;
    const float trackWidth = OPTIONS_SLIDER_TRACK_W;
    const float trackHeight = OPTIONS_SLIDER_TRACK_H;
    const float thumbWidth = OPTIONS_SLIDER_THUMB_W;
    const float thumbHeight = OPTIONS_SLIDER_THUMB_H;
    const float trackX = slider.absX + (slider.absW - trackWidth) * 0.5f;
    const float trackY = slider.absY + (slider.absH - trackHeight) * 0.5f;
    
    // Проверка наведения
    bool hovered = isMouseOverSlider(slider, mouseX, mouseY) || slider.isDragging;
    
    // Рисуем дорожку слайдера
    drawRectangle(trackX, trackY, trackWidth, trackHeight, 
                  sliderTrackTexture, screenW, screenH);
    
    // Вычисляем позицию ползунка
    float normalizedValue = (*slider.value - slider.minValue) / (slider.maxValue - slider.minValue);
    normalizedValue = glm::clamp(normalizedValue, 0.0f, 1.0f);
    float thumbX = trackX + normalizedValue * (trackWidth - thumbWidth);
    float thumbY = trackY + (trackHeight - thumbHeight) * 0.5f;
    
    // Рисуем ползунок
    unsigned int thumbTex = sliderThumbTexture;
    drawRectangle(thumbX, thumbY, thumbWidth, thumbHeight, thumbTex, screenW, screenH);
    
    // Формируем текст слайдера
    std::string displayText = std::string(slider.label) + ": " + 
                             formatSliderValue(*slider.value, slider.decimalPlaces);
    
    // Отрисовываем текст по центру
    glm::vec4 textColor = hovered ? 
        glm::vec4(1.0f, 0.93f, 0.62f, 1.0f) :  // Желтоватый при наведении
        glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);     // Белый обычный
    
    float scale = fitMinecraftTextScale(displayText, trackWidth * 0.92f, trackHeight * 0.8f);
    
    drawMinecraftTextCentered(
        displayText,
        trackX + trackWidth * 0.5f,
        trackY + trackHeight * 0.52f,
        scale,
        screenW,
        screenH,
        textColor
    );
}

// Обработка кликов по слайдеру
bool handleSliderClick(Slider& slider, double mouseX, double mouseY) {
    const float trackWidth = OPTIONS_SLIDER_TRACK_W;
    const float trackHeight = OPTIONS_SLIDER_TRACK_H;
    const float thumbWidth = OPTIONS_SLIDER_THUMB_W;
    const float trackX = slider.absX + (slider.absW - trackWidth) * 0.5f;
    const float trackY = slider.absY + (slider.absH - trackHeight) * 0.5f;
    const bool insideTrack = mouseX >= trackX && mouseX <= trackX + trackWidth &&
                             mouseY >= trackY && mouseY <= trackY + trackHeight;
    if (!insideTrack) {
        slider.isDragging = false;
        return false;
    }
    
    slider.isDragging = true;
    
    // Вычисляем новое значение на основе позиции мыши
    float relativeX = (float)(mouseX - trackX - thumbWidth * 0.5f) /
                     (trackWidth - thumbWidth);
    relativeX = glm::clamp(relativeX, 0.0f, 1.0f);
    
    float rawValue = slider.minValue + relativeX * (slider.maxValue - slider.minValue);
    
    // Применяем шаг
    if (slider.step > 0) {
        rawValue = round(rawValue / slider.step) * slider.step;
    }
    
    *slider.value = glm::clamp(rawValue, slider.minValue, slider.maxValue);
    return true;
}

// Обработка перетаскивания слайдера
void handleSliderDrag(Slider& slider, double mouseX, double mouseY) {
    if (!slider.isDragging) return;
    const float trackWidth = OPTIONS_SLIDER_TRACK_W;
    const float thumbWidth = OPTIONS_SLIDER_THUMB_W;
    const float trackX = slider.absX + (slider.absW - trackWidth) * 0.5f;
    float relativeX = (float)(mouseX - trackX - thumbWidth * 0.5f) / 
                     (trackWidth - thumbWidth);
    relativeX = glm::clamp(relativeX, 0.0f, 1.0f);
    
    float rawValue = slider.minValue + relativeX * (slider.maxValue - slider.minValue);
    
    if (slider.step > 0) {
        rawValue = round(rawValue / slider.step) * slider.step;
    }
    
    *slider.value = glm::clamp(rawValue, slider.minValue, slider.maxValue);
}

// Освобождение слайдера
void releaseSlider(Slider& slider) {
    slider.isDragging = false;
}

// Глобальная переменная для FOV
float currentFOV = 65.0f;  // Стандартное значение FOV

// Функция инициализации слайдера FOV
void initFOVSlider(std::vector<Slider>& sliders) {
    Slider fovSlider;
    
    // Позиция: 10% от верха, 5% левее от середины (т.е. 45% от ширины экрана)
    fovSlider.relX = 0.5f - 0.05f;  // 5% левее от середины = 0.45 (45% ширины)
    fovSlider.relY = 0.1f;          // 10% от верха
    
    // Размеры слайдера
    fovSlider.relW = 0.4f;   // 40% ширины экрана
    fovSlider.relH = 0.08f;  // 8% высоты экрана
    
    // Текст и значения
    fovSlider.label = tr("FOV", "FOV", "FOV");
    fovSlider.minValue = 30.0f;
    fovSlider.maxValue = 110.0f;
    fovSlider.value = &currentFOV;
    fovSlider.step = 1.0f;
    fovSlider.isDragging = false;
    fovSlider.decimalPlaces = 0;  // Целое число, без десятичных знаков
    
    sliders.push_back(fovSlider);
}

void initUI() {
    unsigned int vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vs, 1, &uiVertexShaderSrc, NULL); glCompileShader(vs);
    glShaderSource(fs, 1, &uiFragmentShaderSrc, NULL); glCompileShader(fs);
    uiShaderProgram = glCreateProgram();
    glAttachShader(uiShaderProgram, vs); glAttachShader(uiShaderProgram, fs);
    glLinkProgram(uiShaderProgram);
    glDeleteShader(vs); glDeleteShader(fs);

    float vertices[] = { 0,0,0,1, 1,0,1,1, 1,1,1,0, 0,1,0,0 };
    unsigned int indices[] = {0,1,2,0,2,3};
    glGenVertexArrays(1, &uiVAO); glGenBuffers(1, &uiVBO); glGenBuffers(1, &uiEBO);
    glBindVertexArray(uiVAO);
    glBindBuffer(GL_ARRAY_BUFFER, uiVBO); glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, uiEBO); glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,4*sizeof(float),(void*)0); glEnableVertexAttribArray(0);
    glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,4*sizeof(float),(void*)(2*sizeof(float))); glEnableVertexAttribArray(1);
    glBindVertexArray(0);

    glGenVertexArrays(1, &fontVAO);
    glGenBuffers(1, &fontVBO);
    glGenBuffers(1, &fontEBO);
    glBindVertexArray(fontVAO);
    glBindBuffer(GL_ARRAY_BUFFER, fontVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, fontEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,4*sizeof(float),(void*)0); glEnableVertexAttribArray(0);
    glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,4*sizeof(float),(void*)(2*sizeof(float))); glEnableVertexAttribArray(1);
    glBindVertexArray(0);

    float quadVertices[] = {
        -1.0f, -1.0f,
         1.0f, -1.0f,
         1.0f,  1.0f,
        -1.0f,  1.0f
    };
    unsigned int quadIndices[] = {0, 1, 2, 0, 2, 3};
    glGenVertexArrays(1, &dimVAO);
    glBindVertexArray(dimVAO);
    unsigned int dimVBO, dimEBO;
    glGenBuffers(1, &dimVBO);
    glGenBuffers(1, &dimEBO);
    glBindBuffer(GL_ARRAY_BUFFER, dimVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, dimEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(quadIndices), quadIndices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
}

unsigned int loadUITexture(const char* path) {
    unsigned int tex = 0;
    int w, h, ch;
    unsigned char* data = stbi_load(path, &w, &h, &ch, 4);
    if (data) {
        glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        stbi_image_free(data);
    } else std::cerr << "Failed to load UI texture: " << path << std::endl;
    return tex;
}

bool loadBiomeColorMap(const char* path, BiomeColorMap& map, const glm::vec3& fallback) {
    map = BiomeColorMap{};
    map.fallback = fallback;

    int w = 0, h = 0, ch = 0;
    unsigned char* data = stbi_load(path, &w, &h, &ch, 4);
    if (!data) {
        std::cerr << "Failed to load biome colormap: " << path << std::endl;
        return false;
    }

    map.width = w;
    map.height = h;
    map.pixels.assign(data, data + static_cast<size_t>(w) * h * 4);
    stbi_image_free(data);
    return true;
}

void initBiomeColorAssets() {
    loadBiomeColorMap("textures/colormap/grass.png", grassColorMap, glm::vec3(0.68f, 0.86f, 0.42f));
    loadBiomeColorMap("textures/colormap/foliage.png", foliageColorMap, glm::vec3(0.55f, 0.78f, 0.34f));
    grassSideOverlayTexture = loadUITexture("textures/blocks/grass_t.png");
}

glm::vec3 sampleColorMap(const BiomeColorMap& map, float temperature, float humidity) {
    if (!map.loaded()) return map.fallback;

    temperature = glm::clamp(temperature, 0.0f, 1.0f);
    humidity = glm::clamp(humidity, 0.0f, 1.0f) * temperature;

    const int x = std::clamp(static_cast<int>((1.0f - temperature) * (map.width - 1)), 0, map.width - 1);
    const int y = std::clamp(static_cast<int>((1.0f - humidity) * (map.height - 1)), 0, map.height - 1);
    const size_t idx = (static_cast<size_t>(y) * map.width + x) * 4;

    return glm::vec3(
        map.pixels[idx] / 255.0f,
        map.pixels[idx + 1] / 255.0f,
        map.pixels[idx + 2] / 255.0f
    );
}

glm::vec3 getBiomeTintColor(int wx, int wz, bool foliage) {
    float temp = (biomeNoiseA.GetNoise(static_cast<float>(wx), static_cast<float>(wz)) + 1.0f) * 0.5f;
    float humid = (biomeNoiseB.GetNoise(static_cast<float>(wx), static_cast<float>(wz)) + 1.0f) * 0.5f;

    // Bias ordinary terrain toward Minecraft's warmer plains/forest range.
    // Without this, the low-frequency noise often samples cold colormap areas,
    // making regular grass look like taiga or snowy-biome grass.
    float sampleTemp = glm::clamp(temp * 0.72f + 0.24f, 0.0f, 1.0f);
    float sampleHumid = glm::clamp(humid * 0.82f + 0.10f, 0.0f, 1.0f);
    glm::vec3 tint = sampleColorMap(foliage ? foliageColorMap : grassColorMap, sampleTemp, sampleHumid);

    const glm::vec3 vanillaLikeGreen = foliage ? glm::vec3(0.58f, 0.79f, 0.34f)
                                               : glm::vec3(0.72f, 0.86f, 0.36f);
    tint = glm::mix(tint, vanillaLikeGreen, foliage ? 0.28f : 0.55f);
    tint = glm::mix(tint, glm::vec3(1.0f), foliage ? 0.06f : 0.10f);
    if (!foliage) {
        tint.b *= 0.88f;
        tint.r = std::max(tint.r, tint.g * 0.58f);
    }
    return glm::clamp(tint, glm::vec3(0.0f), glm::vec3(1.0f));
}

bool isBiomeTintedGuiBlockFace(int blockType, int faceIdx, bool& foliage) {
    foliage = (blockType == BLOCK_OAK_LEAVES);
    if (foliage) return true;

    // Match world rendering: grass uses the colormap on its top face.
    // Side grass is handled in-world by a separate overlay texture, so the
    // inventory block model only tints faces that have tintable pixels here.
    return blockType == BLOCK_GRASS && faceIdx == 3;
}

glm::vec3 getGuiBiomeTintColor(bool foliage) {
    glm::vec3 samplePos = gameStarted ? cameraPos : glm::vec3(0.0f);
    if (!std::isfinite(samplePos.x) || !std::isfinite(samplePos.z)) {
        samplePos = glm::vec3(0.0f);
    }

    return getBiomeTintColor(static_cast<int>(std::floor(samplePos.x)),
                             static_cast<int>(std::floor(samplePos.z)),
                             foliage);
}

uint32_t decodeNextUtf8Codepoint(const std::string& text, size_t& index) {
    if (index >= text.size()) return 0;

    unsigned char c0 = static_cast<unsigned char>(text[index++]);
    if (c0 < 0x80) return c0;

    auto readContinuation = [&](uint32_t& value) -> bool {
        if (index >= text.size()) return false;
        unsigned char cx = static_cast<unsigned char>(text[index]);
        if ((cx & 0xC0) != 0x80) return false;
        value = (value << 6) | (cx & 0x3F);
        ++index;
        return true;
    };

    if ((c0 & 0xE0) == 0xC0) {
        uint32_t value = c0 & 0x1F;
        return readContinuation(value) ? value : '?';
    }
    if ((c0 & 0xF0) == 0xE0) {
        uint32_t value = c0 & 0x0F;
        if (!readContinuation(value) || !readContinuation(value)) return '?';
        return value;
    }
    if ((c0 & 0xF8) == 0xF0) {
        uint32_t value = c0 & 0x07;
        if (!readContinuation(value) || !readContinuation(value) || !readContinuation(value)) return '?';
        return value;
    }
    return '?';
}

float getMinecraftGlyphAdvance(uint32_t codepoint, float scale) {
    if (codepoint == ' ') return 4.0f * scale;
    if (codepoint == '\t') return 16.0f * scale;
    if (codepoint > 0xFFFF) codepoint = '?';

    const int page = (codepoint < 128 && minecraftAsciiTexture != 0) ? -1 : static_cast<int>((codepoint >> 8) & 0xFF);
    auto widthIt = minecraftFontPageWidths.find(page);
    if (widthIt == minecraftFontPageWidths.end()) {
        std::array<uint8_t, 256> widths{};
        widths.fill(6);

        const char* fileName = nullptr;
        char unicodeFileName[64];
        if (page == -1) {
            fileName = "fonts/minecraft/ascii.png";
        } else {
            std::snprintf(unicodeFileName, sizeof(unicodeFileName), "fonts/minecraft/unicode_page_%02x.png", page);
            fileName = unicodeFileName;
        }

        int w = 0, h = 0, ch = 0;
        unsigned char* data = stbi_load(fileName, &w, &h, &ch, 4);
        if (data && w == 128 && h == 128) {
            for (int glyph = 0; glyph < 256; ++glyph) {
                const int cellX = (glyph & 0x0F) * 8;
                const int cellY = (glyph >> 4) * 8;
                int minX = 8;
                int maxX = -1;

                for (int py = 0; py < 8; ++py) {
                    for (int px = 0; px < 8; ++px) {
                        const int pixelIndex = ((cellY + py) * w + (cellX + px)) * 4 + 3;
                        if (data[pixelIndex] > 8) {
                            minX = std::min(minX, px);
                            maxX = std::max(maxX, px);
                        }
                    }
                }

                if (maxX >= minX) {
                    widths[glyph] = static_cast<uint8_t>(std::clamp((maxX - minX + 1) + 1, 2, 8));
                } else if (glyph == ' ') {
                    widths[glyph] = 4;
                } else {
                    widths[glyph] = 6;
                }
            }
            stbi_image_free(data);
        } else if (data) {
            stbi_image_free(data);
        }

        widthIt = minecraftFontPageWidths.emplace(page, widths).first;
    }

    const uint32_t glyphIndex = (codepoint < 128 && minecraftAsciiTexture != 0) ? codepoint : (codepoint & 0xFF);
    float advance = static_cast<float>(widthIt->second[glyphIndex]);
    if (page != -1) {
        advance = std::max(advance, 8.0f);
    }
    return advance * scale;
}

float measureMinecraftTextWidth(const std::string& text, float scale) {
    float width = 0.0f;
    size_t index = 0;
    while (index < text.size()) {
        uint32_t codepoint = decodeNextUtf8Codepoint(text, index);
        if (codepoint == '\n') break;
        width += getMinecraftGlyphAdvance(codepoint, scale);
    }
    return width;
}

float fitMinecraftTextScale(const std::string& text, float maxWidth, float maxHeight) {
    const float baseWidth = std::max(1.0f, measureMinecraftTextWidth(text, 1.0f));
    const float widthScale = (maxWidth * 0.72f) / baseWidth;
    const float heightScale = (maxHeight * 0.42f) / 8.0f;
    return std::max(0.5f, std::min(widthScale, heightScale));
}

float fitMinecraftButtonTextScale(const std::string& text, float maxWidth, float maxHeight) {
    float scale = fitMinecraftTextScale(text, maxWidth, maxHeight);
    if (currentLanguage == UILanguage::Russian) {
        scale *= 1.18f;
    }
    return scale;
}

unsigned int getMinecraftFontTexture(uint32_t codepoint) {
    if (codepoint < 128 && minecraftAsciiTexture != 0) {
        return minecraftAsciiTexture;
    }

    const int page = static_cast<int>((codepoint >> 8) & 0xFF);
    auto it = minecraftFontPages.find(page);
    if (it != minecraftFontPages.end()) {
        return it->second != 0 ? it->second : minecraftAsciiTexture;
    }

    char fileName[64];
    std::snprintf(fileName, sizeof(fileName), "fonts/minecraft/unicode_page_%02x.png", page);

    unsigned int tex = 0;
    if (fs::exists(fileName)) {
        tex = loadUITexture(fileName);
    }
    minecraftFontPages[page] = tex;
    return tex != 0 ? tex : minecraftAsciiTexture;
}

void loadMinecraftFontAssets() {
    if (minecraftAsciiTexture == 0 && fs::exists("fonts/minecraft/ascii.png")) {
        minecraftAsciiTexture = loadUITexture("fonts/minecraft/ascii.png");
    }
}

void drawMinecraftGlyph(uint32_t codepoint, float x, float y, float scale, int screenW, int screenH, const glm::vec4& color) {
    unsigned int texture = getMinecraftFontTexture(codepoint);
    if (texture == 0) return;

    if (codepoint > 0xFFFF) codepoint = '?';
    uint32_t glyphIndex = (codepoint < 128 && minecraftAsciiTexture != 0) ? codepoint : (codepoint & 0xFF);

    const int col = static_cast<int>(glyphIndex & 0x0F);
    const int row = static_cast<int>((glyphIndex >> 4) & 0x0F);
    const float u0 = col / 16.0f;
    const float u1 = (col + 1) / 16.0f;
    const float v0 = row / 16.0f;
    const float v1 = (row + 1) / 16.0f;
    const float vertices[] = {
        0.0f, 0.0f, u0, v0,
        1.0f, 0.0f, u1, v0,
        1.0f, 1.0f, u1, v1,
        0.0f, 1.0f, u0, v1
    };

    glm::mat4 proj = glm::ortho(0.0f, static_cast<float>(screenW), static_cast<float>(screenH), 0.0f);
    glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f));
    model = glm::scale(model, glm::vec3(8.0f * scale, 8.0f * scale, 1.0f));

    glUseProgram(uiShaderProgram);
    glUniformMatrix4fv(glGetUniformLocation(uiShaderProgram, "projection"), 1, GL_FALSE, glm::value_ptr(proj));
    glUniformMatrix4fv(glGetUniformLocation(uiShaderProgram, "model"), 1, GL_FALSE, glm::value_ptr(model));
    glUniform1i(glGetUniformLocation(uiShaderProgram, "uUseTexture"), 1);
    glUniform4f(glGetUniformLocation(uiShaderProgram, "uColor"), color.r, color.g, color.b, color.a);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glUniform1i(glGetUniformLocation(uiShaderProgram, "uTexture"), 0);

    glBindVertexArray(fontVAO);
    glBindBuffer(GL_ARRAY_BUFFER, fontVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(vertices), vertices);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
}

void drawMinecraftText(const std::string& text, float x, float y, float scale, int screenW, int screenH, const glm::vec4& color, bool withShadow = true) {
    if (minecraftAsciiTexture == 0 || text.empty()) return;

    if (withShadow) {
        const glm::vec4 shadowColor(0.0f, 0.0f, 0.0f, color.a * 0.9f);
        drawMinecraftText(text, x + scale, y + scale, scale, screenW, screenH, shadowColor, false);
    }

    float cursorX = x;
    size_t index = 0;
    while (index < text.size()) {
        uint32_t codepoint = decodeNextUtf8Codepoint(text, index);
        if (codepoint == '\n') break;
        if (codepoint != ' ' && codepoint != '\t') {
            drawMinecraftGlyph(codepoint, cursorX, y, scale, screenW, screenH, color);
        }
        cursorX += getMinecraftGlyphAdvance(codepoint, scale);
    }

    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void drawMinecraftTextCentered(const std::string& text, float centerX, float centerY, float scale, int screenW, int screenH, const glm::vec4& color) {
    const float width = measureMinecraftTextWidth(text, scale);
    const float height = 8.0f * scale;
    drawMinecraftText(text, centerX - width * 0.5f, centerY - height * 0.5f, scale, screenW, screenH, color, true);
}

glm::vec4 getMenuTextColor(bool hovered) {
    return hovered ? glm::vec4(1.0f, 0.93f, 0.62f, 1.0f) : glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
}

const char* tr(const char* en, const char* ru, const char* jp) {
    switch (currentLanguage) {
        case UILanguage::Russian: return ru;
        case UILanguage::Japanese: return jp;
        default: return en;
    }
}

void updateUILabels() {
    buttons[0].label = tr("Singleplayer", "Одиночная игра", "シングルプレイ");
    buttons[1].label = tr("Multiplayer", "Мультиплеер", "マルチプレイ");
    buttons[2].label = tr("Mods and Resource Packs", "Моды и текстурпаки", "Modとリソースパック");
    buttons[3].label = tr("Options...", "Опции", "設定");
    buttons[4].label = tr("Quit Game", "Выйти из игры", "終了");

    worldButtons[0].label = tr("Play Selected World", "Играть в выбранном мире", "選択したワールドで遊ぶ");
    worldButtons[1].label = tr("Rename", "Переименовать", "名前変更");
    worldButtons[2].label = tr("Delete", "Удалить", "削除");
    worldButtons[3].label = tr("Create New World", "Создать новый мир", "新しいワールドを作成");
    worldButtons[4].label = tr("Re-Create", "Пересоздать", "再作成");
    worldButtons[5].label = tr("Cancel", "Отмена", "キャンセル");

    pauseResumeButton.label = tr("Resume", "Продолжить", "ゲームに戻る");
    pauseExitButton.label = tr("Exit to Menu", "Выйти в меню", "メニューへ戻る");
    deleteConfirmButtons[0].label = tr("Delete", "Удалить", "削除");
    deleteConfirmButtons[1].label = tr("Cancel", "Отмена", "キャンセル");
    languageButtons[0].label = tr("Done", "Готово", "完了");
}

std::string formatFileTime(const fs::file_time_type& fileTime) {
    auto systemTime = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        fileTime - fs::file_time_type::clock::now() + std::chrono::system_clock::now()
    );
    std::time_t tt = std::chrono::system_clock::to_time_t(systemTime);
    std::tm localTm{};
#ifdef _WIN32
    localtime_s(&localTm, &tt);
#else
    localtime_r(&tt, &localTm);
#endif
    char buffer[64];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M", &localTm);
    return buffer;
}

// Вспомогательная функция: проверяет, доступна ли кнопка в меню выбора мира
bool isWorldButtonEnabled(int buttonIndex) {
    switch (buttonIndex) {
        case 0: // "Play Selected World"
            return worldListState.selectedIndex >= 0 &&
                   worldListState.selectedIndex < static_cast<int>(availableWorlds.size());
        case 1: // "Rename"
            return worldListState.selectedIndex >= 0 &&
                   worldListState.selectedIndex < static_cast<int>(availableWorlds.size());
        case 2: // "Delete"
            return worldListState.selectedIndex >= 0 &&
                   worldListState.selectedIndex < static_cast<int>(availableWorlds.size());
        case 3: // "Create New World"
            return true; // всегда доступна
        case 4: // "Re-Create"
            return worldListState.selectedIndex >= 0 &&
                   worldListState.selectedIndex < static_cast<int>(availableWorlds.size());
        case 5: // "Cancel"
            return true; // всегда доступна
        default:
            return true;
    }
}

void refreshWorldMenuEntries() {
    availableWorlds.clear();
    worldMenuEntries.clear();

    if (fs::exists(getSavesRootPath())) {
        for (const auto& saveEntry : fs::directory_iterator(getSavesRootPath())) {
            if (!saveEntry.is_directory()) continue;

            fs::path metadataPath = saveEntry.path() / "world.json";
            if (!fs::exists(metadataPath)) continue;

            std::ifstream in(metadataPath);
            if (!in.is_open()) continue;

            json metadata = json::parse(in, nullptr, false);
            if (metadata.is_discarded()) continue;

            WorldSummary summary;
            summary.folderName = saveEntry.path().filename().string();
            summary.displayName = metadata.value("name", summary.folderName);
            summary.gameMode = metadata.value("gameMode", "survival");
            summary.lastPlayed = fs::last_write_time(metadataPath);
            availableWorlds.push_back(summary);
        }
    }

    std::sort(availableWorlds.begin(), availableWorlds.end(), [](const WorldSummary& a, const WorldSummary& b) {
        return a.lastPlayed > b.lastPlayed;
    });

    for (const auto& world : availableWorlds) {
        MenuListEntry entry;
        entry.title = world.displayName;
        entry.subtitle = world.folderName + " (" + formatFileTime(world.lastPlayed) + ")";
        entry.detail = tr("Game Mode: Survival", "Режим игры: Выживание", "ゲームモード: サバイバル");
        worldMenuEntries.push_back(entry);
    }

    if (worldMenuEntries.empty()) {
        worldMenuEntries.push_back({
            tr("No worlds yet", "Миров пока нет", "ワールドはまだありません"),
            tr("Create one with the button below", "Создай его кнопкой ниже", "下のボタンで作成できます"),
            tr("Game Mode: Survival", "Режим игры: Выживание", "ゲームモード: サバイバル")
        });
    }
    
    if (!selectedWorldFolderName.empty()) {
        worldListState.currentIndex = -1;
        for (int i = 0; i < static_cast<int>(availableWorlds.size()); ++i) {
            if (availableWorlds[i].folderName == selectedWorldFolderName) {
                worldListState.currentIndex = i;
                break;
            }
        }
    } else {
        worldListState.currentIndex = -1;
    }

    worldListState.selectedIndex = -1;
    worldListState.lastClickedIndex = -1;
}

void refreshLanguageMenuEntries() {
    languageMenuEntries.clear();
    languageMenuEntries.push_back({"Русский", "", ""});
    languageMenuEntries.push_back({"English", "", ""});
    languageMenuEntries.push_back({"日本語", "", ""});

    languageListState.currentIndex =
        currentLanguage == UILanguage::Russian ? 0 :
        currentLanguage == UILanguage::English ? 1 : 2;
    languageListState.selectedIndex = languageListState.currentIndex;
}

void applyLanguageSelection(int index) {
    if (index == 0) currentLanguage = UILanguage::Russian;
    else if (index == 1) currentLanguage = UILanguage::English;
    else if (index == 2) currentLanguage = UILanguage::Japanese;
    updateUILabels();
    refreshLanguageMenuEntries();
    refreshWorldMenuEntries();
}

bool hasSavedWorld() {
    fs::path chunksPath = getCurrentChunksPath();
    if (chunksPath.empty() || !fs::exists(chunksPath) || !fs::is_directory(chunksPath)) {
        return false;
    }

    for (const auto& entry : fs::directory_iterator(chunksPath)) {
        if (entry.is_regular_file()) {
            return true;
        }
    }
    return false;
}

void loadMenuTextures() {
    menuBackgroundLightTexture = loadUITexture("textures/background_light.png");
    menuBackgroundDarkTexture = loadUITexture("textures/background_dark.png");
    menuBackgroundTexture = menuBackgroundLightTexture != 0 ? menuBackgroundLightTexture : loadUITexture("textures/menu_background.jpg");
    menuButtonTexture      = loadUITexture("textures/menu_button.png");
    menuButtonHighlightTexture = loadUITexture("textures/menu_button_highlighted.png");
    menuPhotoTexture       = loadUITexture("textures/menu_photo.png");
    languageButtonTexture = loadUITexture("textures/language.png");
    menuButtonDisabledTexture = loadUITexture("textures/menu_button_disabled.png");
    loadMinecraftFontAssets();
}

void loadHUDTextures() {
    hotbarTexture    = loadUITexture("textures/Hotbar.png");
    heartFullTexture  = loadUITexture("textures/heart_full.png");
    heartHalfTexture  = loadUITexture("textures/heart_half.png");
    hotbarSelTexture  = loadUITexture("textures/hotbar_sel.png");
    heartContTexture  = loadUITexture("textures/heart_cont.png");
    foodEmptyTexture  = loadUITexture("textures/Food_empty.png");
    foodFullTexture   = loadUITexture("textures/Food_full.png");
    foodHalfTexture   = loadUITexture("textures/Food_half.png");
    inventoryTexture  = loadUITexture("textures/creative_inventory.png");
    inventoryScrollerTexture = loadUITexture("textures/scroller.png");
    inventoryScrollerDisabledTexture = loadUITexture("textures/disable_scroller.png");
    if (!inventoryScrollerDisabledTexture) {
        inventoryScrollerDisabledTexture = inventoryScrollerTexture;
    }
}

void updateButtonPositions(int screenW, int screenH) {
    for (auto& btn : buttons) btn.updateAbsolute(screenW, screenH);
    for (auto& btn : worldButtons) btn.updateAbsolute(screenW, screenH);
    for (auto& btn : languageButtons) btn.updateAbsolute(screenW, screenH);
    pauseResumeButton.updateAbsolute(screenW, screenH);
    pauseExitButton.updateAbsolute(screenW, screenH);
}

void updatePhotoPosition(int screenW, int screenH) {
    photoAbsW = photoRelW * screenW; photoAbsH = photoRelH * screenH;
    photoAbsX = photoRelX * screenW - photoAbsW / 2;
    photoAbsY = photoRelY * screenH - photoAbsH / 2;
}

void drawRectangle(float x, float y, float w, float h, unsigned int texture, int screenW, int screenH) {
    glm::mat4 proj = glm::ortho(0.0f, (float)screenW, (float)screenH, 0.0f);
    glUseProgram(uiShaderProgram);
    glUniform1i(glGetUniformLocation(uiShaderProgram, "uUseTexture"), 1);
    glUniform4f(glGetUniformLocation(uiShaderProgram, "uColor"), 1.0f, 1.0f, 1.0f, 1.0f);
    glUniformMatrix4fv(glGetUniformLocation(uiShaderProgram,"projection"),1,GL_FALSE,glm::value_ptr(proj));
    glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(x,y,0));
    model = glm::scale(model, glm::vec3(w,h,1));
    glUniformMatrix4fv(glGetUniformLocation(uiShaderProgram,"model"),1,GL_FALSE,glm::value_ptr(model));
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texture);
    glUniform1i(glGetUniformLocation(uiShaderProgram,"uTexture"),0);
    glBindVertexArray(uiVAO); glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_INT,0);
}

void drawRectangleUV(float x, float y, float w, float h, unsigned int texture, int screenW, int screenH, float u0, float v0, float u1, float v1) {
    glm::mat4 proj = glm::ortho(0.0f, static_cast<float>(screenW), static_cast<float>(screenH), 0.0f);
    const float vertices[] = {
        0.0f, 0.0f, u0, v1,
        1.0f, 0.0f, u1, v1,
        1.0f, 1.0f, u1, v0,
        0.0f, 1.0f, u0, v0
    };

    glUseProgram(uiShaderProgram);
    glUniform1i(glGetUniformLocation(uiShaderProgram, "uUseTexture"), 1);
    glUniform4f(glGetUniformLocation(uiShaderProgram, "uColor"), 1.0f, 1.0f, 1.0f, 1.0f);
    glUniformMatrix4fv(glGetUniformLocation(uiShaderProgram, "projection"), 1, GL_FALSE, glm::value_ptr(proj));

    glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f));
    model = glm::scale(model, glm::vec3(w, h, 1.0f));
    glUniformMatrix4fv(glGetUniformLocation(uiShaderProgram, "model"), 1, GL_FALSE, glm::value_ptr(model));

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glUniform1i(glGetUniformLocation(uiShaderProgram, "uTexture"), 0);

    glBindVertexArray(fontVAO);
    glBindBuffer(GL_ARRAY_BUFFER, fontVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(vertices), vertices);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
    glBindVertexArray(0);
}

void drawTiledBackground(unsigned int texture, int screenW, int screenH, float x = 0.0f, float y = 0.0f, float w = -1.0f, float h = -1.0f, float tileSize = 96.0f) {
    if (texture == 0) return;

    if (w < 0.0f) w = static_cast<float>(screenW);
    if (h < 0.0f) h = static_cast<float>(screenH);

    const int tilesX = static_cast<int>(std::ceil(w / tileSize));
    const int tilesY = static_cast<int>(std::ceil(h / tileSize));

    for (int ty = 0; ty < tilesY; ++ty) {
        for (int tx = 0; tx < tilesX; ++tx) {
            float drawX = x + tx * tileSize;
            float drawY = y + ty * tileSize;
            float drawW = std::min(tileSize, x + w - drawX);
            float drawH = std::min(tileSize, y + h - drawY);
            if (drawW > 0.0f && drawH > 0.0f) {
                drawRectangleUV(drawX, drawY, drawW, drawH, texture, screenW, screenH, 0.0f, 0.0f, drawW / tileSize, drawH / tileSize);
            }
        }
    }
}

void drawColorRectangle(float x, float y, float w, float h, int screenW, int screenH, const glm::vec4& color) {
    glm::mat4 proj = glm::ortho(0.0f, static_cast<float>(screenW), static_cast<float>(screenH), 0.0f);
    glUseProgram(uiShaderProgram);
    glUniform1i(glGetUniformLocation(uiShaderProgram, "uUseTexture"), 0);
    glUniform4f(glGetUniformLocation(uiShaderProgram, "uColor"), color.r, color.g, color.b, color.a);
    glUniformMatrix4fv(glGetUniformLocation(uiShaderProgram, "projection"), 1, GL_FALSE, glm::value_ptr(proj));
    glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f));
    model = glm::scale(model, glm::vec3(w, h, 1.0f));
    glUniformMatrix4fv(glGetUniformLocation(uiShaderProgram, "model"), 1, GL_FALSE, glm::value_ptr(model));
    glBindVertexArray(uiVAO);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
}

void drawFrame(float x, float y, float w, float h, int screenW, int screenH, const glm::vec4& color, float thickness = 2.0f) {
    drawColorRectangle(x, y, w, thickness, screenW, screenH, color);
    drawColorRectangle(x, y + h - thickness, w, thickness, screenW, screenH, color);
    drawColorRectangle(x, y, thickness, h, screenW, screenH, color);
    drawColorRectangle(x + w - thickness, y, thickness, h, screenW, screenH, color);
}

bool isInsideRect(float px, float py, float x, float y, float w, float h) {
    return px >= x && px <= x + w && py >= y && py <= y + h;
}

void renderMenuList(const MenuListState& state, const std::vector<MenuListEntry>& entries, int screenW, int screenH) {
    const float contentHeight = entries.size() * state.rowHeight;
    const float maxScroll = std::max(0.0f, contentHeight - state.h);
    const float scroll = std::clamp(state.scroll, 0.0f, maxScroll);
    const float verticalOffset = contentHeight < state.h ? (state.h - contentHeight) * 0.5f : 0.0f;

    for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
        const float rowY = state.y + verticalOffset + i * state.rowHeight - scroll;
        if (rowY + state.rowHeight < state.y || rowY > state.y + state.h) continue;

        const bool selected = (i == state.selectedIndex);
        const bool hovered = (i == state.hoveredIndex);

        if (selected) {
            drawColorRectangle(state.x + 4.0f, rowY + 4.0f, state.w - 8.0f, state.rowHeight - 8.0f, screenW, screenH, glm::vec4(0.0f, 0.0f, 0.0f, 0.82f));
            drawFrame(state.x + 4.0f, rowY + 4.0f, state.w - 8.0f, state.rowHeight - 8.0f, screenW, screenH, glm::vec4(0.62f, 0.62f, 0.62f, 0.95f), 2.0f);
        }
        const float centerX = state.x + state.w * 0.5f;
        const float textX = state.x + 18.0f;
        const bool simpleCentered = entries[i].subtitle.empty() && entries[i].detail.empty();
        if (simpleCentered) {
            drawMinecraftTextCentered(entries[i].title, centerX, rowY + state.rowHeight * 0.5f, 3.6f, screenW, screenH, glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
        } else {
            drawMinecraftText(entries[i].title, textX, rowY + 10.0f, 3.2f, screenW, screenH, glm::vec4(1.0f, 1.0f, 1.0f, 1.0f), true);
            if (!entries[i].subtitle.empty()) {
                drawMinecraftText(entries[i].subtitle, textX, rowY + 50.0f, 1.9f, screenW, screenH, glm::vec4(0.72f, 0.72f, 0.72f, 1.0f), true);
            }
        }
        if (!simpleCentered && !entries[i].detail.empty()) {
            drawMinecraftText(entries[i].detail, textX, rowY + 78.0f, 1.9f, screenW, screenH, glm::vec4(0.72f, 0.72f, 0.72f, 1.0f), true);
        }
    }
}

bool handleMenuListClick(MenuListState& state, const std::vector<MenuListEntry>& entries, double mx, double my, double now, int& appliedIndex) {
    appliedIndex = -1;
    if (!isInsideRect(static_cast<float>(mx), static_cast<float>(my), state.x, state.y, state.w, state.h)) return false;

    const float contentHeight = entries.size() * state.rowHeight;
    const float maxScroll = std::max(0.0f, contentHeight - state.h);
    state.scroll = std::clamp(state.scroll, 0.0f, maxScroll);
    const float verticalOffset = contentHeight < state.h ? (state.h - contentHeight) * 0.5f : 0.0f;

    const float localY = static_cast<float>(my) - state.y - verticalOffset + state.scroll;
    const int index = static_cast<int>(localY / state.rowHeight);
    if (index < 0 || index >= static_cast<int>(entries.size())) return true;

    if (state.lastClickedIndex == index && (now - state.lastClickTime) <= 0.30) {
        state.selectedIndex = index;
        appliedIndex = index;
    } else {
        state.selectedIndex = index;
    }

    state.lastClickedIndex = index;
    state.lastClickTime = now;
    return true;
}

void scrollMenuList(MenuListState& state, const std::vector<MenuListEntry>& entries, double offset) {
    const float contentHeight = entries.size() * state.rowHeight;
    const float maxScroll = std::max(0.0f, contentHeight - state.h);
    state.scroll = std::clamp(state.scroll - static_cast<float>(offset) * 28.0f, 0.0f, maxScroll);
}

bool isMouseOverButton(const Button& btn, double mouseX, double mouseY) {
    return mouseX >= btn.absX && mouseX <= btn.absX + btn.absW &&
           mouseY >= btn.absY && mouseY <= btn.absY + btn.absH;
}


void drawDimOverlay(int screenW, int screenH, float alpha) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    
    glUseProgram(dimShaderProgram);
    glUniform4f(glGetUniformLocation(dimShaderProgram, "uColor"), 0.0f, 0.0f, 0.0f, alpha);
    glBindVertexArray(dimVAO);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
    
    glDisable(GL_BLEND);
}

void syncInventoryHotbarFromGameHotbar() {
    for (int i = 0; i < 9; ++i) {
        playerInventoryItems[27 + i] = playerInventoryItems[27 + i];
    }
}

// Рисует инвентарь по центру экрана
void renderInventory(int screenW, int screenH) {
    if (!inventoryTexture) return;
    
    constexpr float INVENTORY_UI_SCALE = 2.6f;
    const int INV_W = static_cast<int>(195.0f * INVENTORY_UI_SCALE);
    const int INV_H = static_cast<int>(136.0f * INVENTORY_UI_SCALE);
    
    int posX = (screenW - INV_W) / 2;
    int posY = (screenH - INV_H) / 2;
    
    // Сохраняем состояния OpenGL
    GLboolean depthEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullEnabled = glIsEnabled(GL_CULL_FACE);
    GLboolean blendEnabled = glIsEnabled(GL_BLEND);
    GLboolean scissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean depthMask;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    GLint oldViewport[4];
    glGetIntegerv(GL_VIEWPORT, oldViewport);
    GLint oldProgram;
    glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
    GLint oldVAO;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
    GLint blendSrc, blendDst;
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrc);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDst);
    
    // Рисуем фон инвентаря
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    
    glUseProgram(uiShaderProgram);
    
    drawColorRectangle(
        static_cast<float>(posX), static_cast<float>(posY),
        static_cast<float>(INV_W), static_cast<float>(INV_H),
        screenW, screenH, glm::vec4(0.78f, 0.78f, 0.78f, 1.0f));
    
    drawFrame(
        static_cast<float>(posX), static_cast<float>(posY),
        static_cast<float>(INV_W), static_cast<float>(INV_H),
        screenW, screenH, glm::vec4(0.18f, 0.18f, 0.18f, 1.0f), 2.0f);
    
    drawRectangle(static_cast<float>(posX), static_cast<float>(posY),
                  static_cast<float>(INV_W), static_cast<float>(INV_H),
                  inventoryTexture, screenW, screenH);
    
    // Вычисляем размеры слотов
    const float scaleX = INV_W / 195.0f;
    const float scaleY = INV_H / 136.0f;
    const int slotW = static_cast<int>(18.0f * scaleX);
    const int slotH = static_cast<int>(18.0f * scaleY);
    
    const glm::mat4 blockPreviewProj = glm::perspective(glm::radians(25.0f), 1.0f, 0.01f, 100.0f);
    const glm::mat4 blockPreviewView = glm::lookAt(
        glm::vec3(0.0f, 0.0f, 3.5f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 blockPreviewModel = glm::scale(
        glm::rotate(glm::rotate(glm::mat4(1.0f), glm::radians(30.0f), glm::vec3(1.0f, 0.0f, 0.0f)),
                    glm::radians(225.0f), glm::vec3(0.0f, 1.0f, 0.0f)),
        glm::vec3(1.0f));
    
    // Собираем все предметы для списка
    std::vector<int> allItemIds;
    allItemIds.reserve(itemTypes.size());
    for (const auto& kv : itemTypes) allItemIds.push_back(kv.first);
    std::sort(allItemIds.begin(), allItemIds.end());
    
    const int listStartX = posX + static_cast<int>(8.0f * scaleX);
    const int listStartY = posY + static_cast<int>(17.0f * scaleY);
    const int listCols = 9;
    const int listRowsVisible = 5;
    
    const int totalRows = static_cast<int>((allItemIds.size() + listCols - 1) / listCols);
    const int maxScrollRow = std::max(0, totalRows - listRowsVisible);
    inventoryScrollRow = std::clamp(inventoryScrollRow, 0, maxScrollRow);
    
    // === Рисуем список всех предметов ===
    const int startIndex = inventoryScrollRow * listCols;
    for (int row = 0; row < listRowsVisible; ++row) {
        for (int col = 0; col < listCols; ++col) {
            const int idx = startIndex + row * listCols + col;
            if (idx < 0 || idx >= static_cast<int>(allItemIds.size())) continue;
            
            const int itemId = allItemIds[idx];
            const int itemSpacingX = 1; // Отступ между предметами по X
            const int itemSpacingY = 1; // Отступ между предметами по Y
            const int x = listStartX + col * (slotW + itemSpacingX);
            const int y = listStartY + row * (slotH + itemSpacingY);
            const int itemPadding = std::max(1, std::min(slotW, slotH) / 8);
            const int itemSize = std::max(8, std::min(slotW, slotH) - itemPadding * 2);
            
            const auto it = itemTypes.find(itemId);
            const bool isBlockItem = (it == itemTypes.end()) || it->second.isBlock;
            
            if (isBlockItem) {
                glEnable(GL_SCISSOR_TEST);
                glScissor(x, screenH - y - slotH, slotW, slotH);
                glEnable(GL_DEPTH_TEST);
                glDepthMask(GL_TRUE);
                glDisable(GL_BLEND);
                glEnable(GL_CULL_FACE);
                
                glUseProgram(shaderProgram);
                glUniformMatrix4fv(u_viewLoc, 1, GL_FALSE, glm::value_ptr(blockPreviewView));
                glUniformMatrix4fv(u_projLoc, 1, GL_FALSE, glm::value_ptr(blockPreviewProj));
                glUniformMatrix4fv(u_modelLoc, 1, GL_FALSE, glm::value_ptr(blockPreviewModel));
                glUniform1f(u_sunIntensity_location, 1.0f);
                glUniform1f(u_ambientBase_location, 0.55f);
                glUniform1i(u_isWater_location, 0);
                
                int viewportY = screenH - y - slotH + itemPadding;
                glViewport(x + itemPadding, viewportY, itemSize, itemSize);
                glClear(GL_DEPTH_BUFFER_BIT);
                renderSingleBlockModel(itemId);
                
                glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);
                glDisable(GL_DEPTH_TEST);
                glDisable(GL_CULL_FACE);
                glDisable(GL_SCISSOR_TEST);
                glDepthMask(GL_FALSE);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glUseProgram(uiShaderProgram);
            } else {
                renderItemIconFlat(itemId, x + itemPadding, y + itemPadding, itemSize, screenW, screenH);
            }
        }
    }
    
    // === Рисуем слоты инвентаря игрока (3x9) ===
    syncInventoryHotbarFromGameHotbar();
    
    const int playerInvStartX = posX + static_cast<int>(8.0f * scaleX);
    const int playerInvStartY = posY + static_cast<int>(58.0f * scaleY);
    
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 9; ++col) {
            const int idx = row * 9 + col;
            if (playerInventoryItems[idx].blockType == 0) continue;
            
            const int itemId = playerInventoryItems[idx].blockType;
            const int x = playerInvStartX + col * slotW;
            const int y = playerInvStartY + row * slotH;
            const int itemPadding = std::max(1, std::min(slotW, slotH) / 8);
            const int itemSize = std::max(8, std::min(slotW, slotH) - itemPadding * 2);
            
            const auto it = itemTypes.find(itemId);
            const bool isBlockItem = (it == itemTypes.end()) || it->second.isBlock;
            
            if (isBlockItem) {
                glEnable(GL_SCISSOR_TEST);
                glScissor(x, screenH - (y + slotH), slotW, slotH);
                glEnable(GL_DEPTH_TEST);
                glDepthMask(GL_TRUE);
                glDisable(GL_BLEND);
                glEnable(GL_CULL_FACE);
                
                glUseProgram(shaderProgram);
                glUniformMatrix4fv(u_viewLoc, 1, GL_FALSE, glm::value_ptr(blockPreviewView));
                glUniformMatrix4fv(u_projLoc, 1, GL_FALSE, glm::value_ptr(blockPreviewProj));
                glUniformMatrix4fv(u_modelLoc, 1, GL_FALSE, glm::value_ptr(blockPreviewModel));
                glUniform1f(u_sunIntensity_location, 1.0f);
                glUniform1f(u_ambientBase_location, 0.55f);
                glUniform1i(u_isWater_location, 0);
                
                glViewport(x + itemPadding, screenH - (y + itemPadding + itemSize), itemSize, itemSize);
                glClear(GL_DEPTH_BUFFER_BIT);
                renderSingleBlockModel(itemId);
                
                glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);
                glDisable(GL_DEPTH_TEST);
                glDisable(GL_CULL_FACE);
                glDisable(GL_SCISSOR_TEST);
                glDepthMask(GL_FALSE);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glUseProgram(uiShaderProgram);
            } else {
                renderItemIconFlat(itemId, x + itemPadding, y + itemPadding, itemSize, screenW, screenH);
            }
            
            // Отрисовка количества
            if (playerInventoryItems[idx].count > 1) {
                std::string countStr = std::to_string(playerInventoryItems[idx].count);
                drawMinecraftText(
                    countStr,
                    x + slotW - measureMinecraftTextWidth(countStr, 1.5f) - 2,
                    y + slotH - 12,
                    1.5f, screenW, screenH,
                    glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
            }
        }
    }
    
    // === Рисуем хотбар в инвентаре (последние 9 слотов) ===
    const int hbStartX = posX + static_cast<int>(6.0f * scaleX);
    const int hbStartY = posY + static_cast<int>(111.0f * scaleY);
    
    for (int i = 0; i < 9; ++i) {
        const int invIdx = 27 + i;
        if (playerInventoryItems[invIdx].blockType == 0) continue;
        
        const int itemId = playerInventoryItems[invIdx].blockType;
        const int x = hbStartX + i * slotW + 8;
        const int y = hbStartY;
        const int itemPadding = std::max(1, std::min(slotW, slotH) / 8);
        const int itemSize = std::max(8, std::min(slotW, slotH) - itemPadding * 2);
        
        const auto it = itemTypes.find(itemId);
        const bool isBlockItem = (it == itemTypes.end()) || it->second.isBlock;
        
        if (isBlockItem) {
            glEnable(GL_SCISSOR_TEST);
            glScissor(x, screenH - (y + slotH), slotW, slotH);
            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
            glEnable(GL_CULL_FACE);
            
            glUseProgram(shaderProgram);
            glUniformMatrix4fv(u_viewLoc, 1, GL_FALSE, glm::value_ptr(blockPreviewView));
            glUniformMatrix4fv(u_projLoc, 1, GL_FALSE, glm::value_ptr(blockPreviewProj));
            glUniformMatrix4fv(u_modelLoc, 1, GL_FALSE, glm::value_ptr(blockPreviewModel));
            glUniform1f(u_sunIntensity_location, 1.0f);
            glUniform1f(u_ambientBase_location, 0.55f);
            glUniform1i(u_isWater_location, 0);
            
            glViewport(x + itemPadding, screenH - (y + itemPadding + itemSize), itemSize, itemSize);
            glClear(GL_DEPTH_BUFFER_BIT);
            renderSingleBlockModel(itemId);
            
            glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
            glDisable(GL_SCISSOR_TEST);
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glUseProgram(uiShaderProgram);
        } else {
            renderItemIconFlat(itemId, x + itemPadding, y + itemPadding, itemSize, screenW, screenH);
        }
        
        // Отрисовка количества
        if (playerInventoryItems[invIdx].count > 1) {
            std::string countStr = std::to_string(playerInventoryItems[invIdx].count);
            drawMinecraftText(
                countStr,
                x + slotW - measureMinecraftTextWidth(countStr, 1.5f) - 8,
                y + slotH - 24,
                2.1f, screenW, screenH,
                glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
        }
    }
    
    // === Рисуем скроллер ===
    const bool canScroll = maxScrollRow > 0;
    unsigned int scrollTex = canScroll ? inventoryScrollerTexture : inventoryScrollerDisabledTexture;
    if (scrollTex == 0) scrollTex = inventoryScrollerTexture;
    
    if (scrollTex != 0) {
        const int trackX = posX + static_cast<int>(174.0f * scaleX) + 1;
        const int trackTopY = posY + static_cast<int>(17.0f * scaleY);
        const int trackBottomY = posY + static_cast<int>(126.0f * scaleY);
        const int trackH = std::max(1, trackBottomY - trackTopY);
        const int scrollerW = std::max(8, static_cast<int>((186.0f - 174.0f) * scaleX));
        const int scrollerH = std::max(8, static_cast<int>(15.0f * scaleY));
        
        int scrollerY = trackTopY;
        if (canScroll) {
            const float t = (maxScrollRow > 0) ? (static_cast<float>(inventoryScrollRow) / maxScrollRow) : 0.0f;
            scrollerY = trackTopY + static_cast<int>(t * std::max(0, trackH - scrollerH));
        }
        
        glUseProgram(uiShaderProgram);
        glBindVertexArray(uiVAO);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        
        drawRectangle(static_cast<float>(trackX), static_cast<float>(scrollerY),
                     static_cast<float>(scrollerW), static_cast<float>(scrollerH),
                     scrollTex, screenW, screenH);
    }
    
    // Восстанавливаем состояния OpenGL
    glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);
    glUseProgram(oldProgram);
    glBindVertexArray(oldVAO);
    
    if (depthEnabled) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (cullEnabled) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    if (blendEnabled) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (scissorEnabled) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
    glDepthMask(depthMask);
    glBlendFunc(blendSrc, blendDst);
}

void drawHUD(int screenW, int screenH, float currentTime)
{
    if (!hotbarTexture ||
        !heartFullTexture ||
        !heartHalfTexture ||
        !heartContTexture ||
        !hotbarSelTexture)
    {
        return;
    }

    // =========================================================
    // HOTBAR SETTINGS
    // =========================================================

    const int SLOT_SIZE = 60;
    const int SLOT_SPACING = -4;
    const int HOTBAR_SLOTS = 9;

    const int totalWidth =
        HOTBAR_SLOTS * SLOT_SIZE +
        (HOTBAR_SLOTS - 1) * SLOT_SPACING;

    const int startX = (screenW - totalWidth) / 2;
    const int startY = screenH - SLOT_SIZE - 5;

    // =========================================================
    // SAVE OPENGL STATE
    // =========================================================

    GLboolean depthEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean blendEnabled = glIsEnabled(GL_BLEND);
    GLboolean cullEnabled  = glIsEnabled(GL_CULL_FACE);
    GLboolean scissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean prevDepthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &prevDepthMask);

    GLint oldViewport[4];
    glGetIntegerv(GL_VIEWPORT, oldViewport);

    // =========================================================
    // DRAW 2D HOTBAR BACKGROUND
    // =========================================================

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(uiShaderProgram);

    drawRectangle(
        startX,
        startY,
        totalWidth,
        SLOT_SIZE,
        hotbarTexture,
        screenW,
        screenH
    );

    // =========================================================
    // DRAW SELECTED SLOT
    // =========================================================

    {
        int selX = startX + currentHotbarSlot * (SLOT_SIZE + SLOT_SPACING);

        drawRectangle(
            selX - 4,
            startY - 4,
            SLOT_SIZE + 8,
            SLOT_SIZE + 8,
            hotbarSelTexture,
            screenW,
            screenH
        );
    }

    // =========================================================
    // PREPARE FOR ITEM RENDER
    // =========================================================

    glm::mat4 proj = glm::perspective(glm::radians(25.0f), 1.0f, 0.01f, 100.0f);
    glm::mat4 view = glm::lookAt(glm::vec3(0.0f, 0.0f, 3.5f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));

    // =========================================================
    // DRAW 3D BLOCKS FIRST
    // =========================================================

    for (int i = 0; i < HOTBAR_SLOTS; i++)
    {
        const int invIdx = 27 + i;
        if (playerInventoryItems[invIdx].blockType == 0) continue;

        const int itemId = playerInventoryItems[invIdx].blockType;
        const auto itemIt = itemTypes.find(itemId);
        const bool isBlockItem = (itemIt == itemTypes.end()) || itemIt->second.isBlock;

        if (!isBlockItem) continue; // Пропускаем не-блоки, нарисуем их позже

        const int slotX = startX + i * (SLOT_SIZE + SLOT_SPACING);
        const int slotY = startY;
        const int itemPadding = 8;
        const int itemSize = SLOT_SIZE - itemPadding * 2;

        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        glEnable(GL_SCISSOR_TEST);
        glUseProgram(shaderProgram);

        glUniformMatrix4fv(u_viewLoc, 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(u_projLoc, 1, GL_FALSE, glm::value_ptr(proj));
        glUniform1f(u_sunIntensity_location, 1.0f);
        glUniform1f(u_ambientBase_location, 0.55f);
        glUniform1i(u_isWater_location, 0);

        int viewportX = slotX + itemPadding;
        int viewportY = screenH - (slotY + itemPadding + itemSize);
        glViewport(viewportX, viewportY, itemSize, itemSize);
        glScissor(viewportX, viewportY, itemSize, itemSize);
        glClear(GL_DEPTH_BUFFER_BIT);

        glm::mat4 model = glm::mat4(1.0f);
        model = glm::rotate(model, glm::radians(30.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        model = glm::rotate(model, glm::radians(225.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, glm::vec3(0.87f));
        glUniformMatrix4fv(u_modelLoc, 1, GL_FALSE, glm::value_ptr(model));
        
        glDisable(GL_CULL_FACE);
        renderSingleBlockModel(itemId);
        glEnable(GL_CULL_FACE);
    }

    // =========================================================
    // RESTORE VIEWPORT AND STATE FOR 2D ITEMS
    // =========================================================

    glViewport(oldViewport[0], oldViewport[1], oldViewport[2], oldViewport[3]);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glUseProgram(uiShaderProgram);

    // =========================================================
    // DRAW 2D ITEMS SECOND
    // =========================================================

    for (int i = 0; i < HOTBAR_SLOTS; i++)
    {
        const int invIdx = 27 + i;
        if (playerInventoryItems[invIdx].blockType == 0) continue;

        const int itemId = playerInventoryItems[invIdx].blockType;
        const auto itemIt = itemTypes.find(itemId);
        const bool isBlockItem = (itemIt == itemTypes.end()) || itemIt->second.isBlock;

        if (isBlockItem) continue; // Блоки уже нарисованы

        const int slotX = startX + i * (SLOT_SIZE + SLOT_SPACING);
        const int slotY = startY;
        const int itemPadding = 10;
        const int itemSize = SLOT_SIZE - itemPadding * 2;

        renderItemIconFlat(itemId, slotX + itemPadding, slotY + itemPadding, itemSize, screenW, screenH);

        // Отрисовка количества
        if (playerInventoryItems[invIdx].count > 1) {
            std::string countStr = std::to_string(playerInventoryItems[invIdx].count);
            drawMinecraftText(
                countStr,
                slotX + SLOT_SIZE - measureMinecraftTextWidth(countStr, 1.5f) - 14,
                slotY + SLOT_SIZE - 25,
                2.4f, screenW, screenH,
                glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
        }
    }
    // Отрисовка количества для блоков (которые уже нарисованы в 3D)
    for (int i = 0; i < HOTBAR_SLOTS; i++)
    {
        const int invIdx = 27 + i;
        if (playerInventoryItems[invIdx].blockType == 0) continue;
        if (playerInventoryItems[invIdx].count <= 1) continue; // Показываем только если >1
        
        const int itemId = playerInventoryItems[invIdx].blockType;
        const auto itemIt = itemTypes.find(itemId);
        const bool isBlockItem = (itemIt == itemTypes.end()) || itemIt->second.isBlock;
        
        if (!isBlockItem) continue; // Только для блоков
        
        const int slotX = startX + i * (SLOT_SIZE + SLOT_SPACING);
        const int slotY = startY;
        
        std::string countStr = std::to_string(playerInventoryItems[invIdx].count);
        drawMinecraftText(
            countStr,
            slotX + SLOT_SIZE - measureMinecraftTextWidth(countStr, 1.5f) - 19,
            slotY + SLOT_SIZE - 25,
            2.4f, screenW, screenH,
            glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
    }

    // =========================================================
    // DRAW HEARTS
    // =========================================================

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(uiShaderProgram);

    const int HEART_SIZE = 25;
    const int HEART_SPACING = -3;

    int heartsTotal = MAX_PLAYER_HEALTH / 2;

    int heartsX = startX;
    int heartsY = startY - HEART_SIZE - 6;

    for (int i = 0; i < heartsTotal; i++)
    {
        int x = heartsX + i * (HEART_SIZE + HEART_SPACING);

        drawRectangle(
            x,
            heartsY,
            HEART_SIZE,
            HEART_SIZE,
            heartContTexture,
            screenW,
            screenH
        );

        int hp = playerHealth - i * 2;

        unsigned int tex = 0;

        if (hp >= 2)
            tex = heartFullTexture;
        else if (hp == 1)
            tex = heartHalfTexture;

        if (tex)
        {
            drawRectangle(
                x,
                heartsY,
                HEART_SIZE,
                HEART_SIZE,
                tex,
                screenW,
                screenH
            );
        }
    }

    // =========================================================
    // DRAW FOOD BAR (right side of the hotbar, opposite the hearts)
    // =========================================================
    if (foodEmptyTexture) {
        const int FOOD_SIZE = 25;
        const int FOOD_SPACING = -3;
        const int foodX = startX + totalWidth - (MAX_PLAYER_FOOD / 2) * (FOOD_SIZE + FOOD_SPACING) + FOOD_SPACING;
        const int foodY = startY - FOOD_SIZE - 6;
        const bool foodIsLow = playerFood <= 6;
        const float shakePhase = currentTime * 18.0f;

        for (int i = 0; i < MAX_PLAYER_FOOD / 2; ++i) {
            const int iconX = foodX + i * (FOOD_SIZE + FOOD_SPACING);
            const int iconFood = playerFood - i * 2;
            int shakeX = 0;
            int shakeY = 0;
            if (foodIsLow) {
                shakeX = static_cast<int>(std::round(std::sin(shakePhase + i * 1.7f) * 1.5f));
                shakeY = static_cast<int>(std::round(std::cos(shakePhase * 1.15f + i * 1.3f) * 1.5f));
            }

            drawRectangle(iconX + shakeX, foodY + shakeY, FOOD_SIZE, FOOD_SIZE,
                          foodEmptyTexture, screenW, screenH);
            unsigned int foodTex = (iconFood >= 2) ? foodFullTexture :
                                   (iconFood == 1 ? foodHalfTexture : 0);
            if (foodTex) {
                drawRectangle(iconX + shakeX, foodY + shakeY, FOOD_SIZE, FOOD_SIZE,
                              foodTex, screenW, screenH);
            }
        }
    }

    // =========================================================
    // RESTORE OPENGL STATE
    // =========================================================

    if (depthEnabled)
        glEnable(GL_DEPTH_TEST);
    else
        glDisable(GL_DEPTH_TEST);

    if (blendEnabled)
        glEnable(GL_BLEND);
    else
        glDisable(GL_BLEND);

    if (cullEnabled)
        glEnable(GL_CULL_FACE);
    else
        glDisable(GL_CULL_FACE);

    glDepthMask(prevDepthMask);
}

// ----------------------------------------------------------------------
// Система настроения
// ----------------------------------------------------------------------
float currentMood = 0.0f;        // Текущее настроение (0-100%)
float lastMoodCheckTime = 0.0f;  // Время последней проверки
std::vector<sf::SoundBuffer> ambientSoundBuffers;  // Хранилище буферов звуков
sf::Sound* ambientSound = nullptr;  // Звук для воспроизведения (используем обычный указатель)
bool ambientSoundPlaying = false;

// ----------------------------------------------------------------------
// Музыка (без изменений)
// ----------------------------------------------------------------------
std::vector<std::string> musicFiles;
sf::Music currentMusic;
int currentTrackIndex = -1;
bool musicPlaying = false, musicTransitioning = false;
float trackStartTime = 0.0f;

void playRandomMusic() {
    if (musicFiles.empty() || musicTransitioning) return;
    musicTransitioning = true;
    static std::random_device rd; static std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, (int)musicFiles.size() - 1);
    int newIndex = dis(gen);
    if (newIndex == currentTrackIndex && musicFiles.size() > 1) newIndex = (newIndex + 1) % musicFiles.size();
    currentTrackIndex = newIndex;
    std::string path = musicFiles[currentTrackIndex];
    currentMusic.stop();
    if (currentMusic.openFromFile(path)) { currentMusic.play(); musicPlaying = true; trackStartTime = glfwGetTime(); }
    musicTransitioning = false;
}
void stopMusic() { musicPlaying = false; musicTransitioning = false; currentMusic.stop(); }
void startMusic() { if (musicFiles.empty()) return; musicPlaying = true; playRandomMusic(); }
void scanMusicFolder() {
    std::string musicDir = "music";
    if (!fs::exists(musicDir)) fs::create_directory(musicDir);
    for (const auto& entry : fs::directory_iterator(musicDir))
        if (entry.is_regular_file()) {
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".wav" || ext == ".ogg" || ext == ".flac" || ext == ".mp3")
                musicFiles.push_back(entry.path().string());
        }
}
void updateMusic() {
    if (!musicPlaying || musicTransitioning) return;
    if (currentMusic.getStatus() == sf::SoundSource::Status::Stopped && glfwGetTime() - trackStartTime > 3.0f) {
        musicPlaying = false; playRandomMusic();
    }
}

// ----------------------------------------------------------------------
// Структура чанка (с обновлённой системой освещения)
// ----------------------------------------------------------------------
struct Chunk {
    glm::ivec2 pos;
    std::shared_ptr<ChunkData> data;
    unsigned int vao[256] = {0}, vbo[256] = {0};
    size_t vertexCount[256] = {0};
    unsigned int grassOverlayVAO = 0, grassOverlayVBO = 0;
    size_t grassOverlayVertexCount = 0;
    bool meshReady = false, dirty = false;
    bool hasCutoutAlpha = false, hasBlendedAlpha = false;

    Chunk(int cx, int cz, bool loadFromFile) : pos(cx, cz) {
        std::lock_guard<std::mutex> lock(chunkMutex);
        if (loadFromFile) {
            std::string filename = (getCurrentChunksPath() / ("chunk_" + std::to_string(cx) + "_" + std::to_string(cz) + ".bin")).string();
            if (fs::exists(filename)) pendingLoad.insert(pos);
            else pendingGen.insert(pos);
        } else pendingGen.insert(pos);
    }
    ~Chunk() {
        for (int i=0; i<256; ++i) if (vao[i]) { glDeleteVertexArrays(1, &vao[i]); glDeleteBuffers(1, &vbo[i]); }
        if (grassOverlayVAO) glDeleteVertexArrays(1, &grassOverlayVAO);
        if (grassOverlayVBO) glDeleteBuffers(1, &grassOverlayVBO);
    }

    bool updateData() {
        if (data) return true;
        std::lock_guard<std::mutex> lock(chunkMutex);
        auto it = pendingData.find(pos);
        if (it != pendingData.end()) {
            data = it->second; pendingData.erase(it);
            meshReady = false; dirty = false; invalidateNeighbors();
            return true;
        }
        return false;
    }
    void invalidateNeighbors() {
        glm::ivec2 neighbors[4] = {{pos.x-1,pos.y},{pos.x+1,pos.y},{pos.x,pos.y-1},{pos.x,pos.y+1}};
        for (auto& npos : neighbors) {
            auto it = loadedChunks.find(npos);
            if (it != loadedChunks.end()) it->second.meshReady = false;
        }
    }
    int getLocalBlock(int x, int y, int z) const { return data ? data->blocks[(x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z] : 0; }
    uint8_t getLocalSkyLight(int x, int y, int z) const { return data ? data->skyLight[(x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z] : 0; }
    uint8_t getLocalBlockLight(int x, int y, int z) const { return data ? data->blockLight[(x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z] : 0; }

    void setLocalSkyLight(int x, int y, int z, uint8_t val) {
        if (!data) return;
        data->skyLight[(x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z] = val;
        // можно не помечать грязным меш, т.к. освещение обновляется глобально
    }
    void setLocalBlockLight(int x, int y, int z, uint8_t val) {
        if (!data) return;
        data->blockLight[(x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z] = val;
    }

    void setLocalBlock(int x, int y, int z, int id) {
        if (!data) return;
        int idx = (x * CHUNK_SIZE_Y + y) * CHUNK_SIZE_Z + z;
        int oldId = data->blocks[idx];
        data->blocks[idx] = id;
        dirty = true;
        // Не сбрасываем meshReady сразу: старый меш остаётся на экране,
        // а новая геометрия планируется в очередь и пересобирается по бюджету кадра.
        // Это убирает фриз и исчезновение чанка при обычной установке/ломании блока.
    }

    bool isAOSolid(int wx, int wy, int wz) const {
        int blockId = getBlockAtForMesh(wx, wy, wz);
        if (blockId == BLOCK_UNKNOWN) return false;
        return isOpaque(blockId);
    }

    float getVertexAO(int lx, int ly, int lz, const glm::vec3& normal, const glm::vec3& vertexOffset) const {
        int wx = pos.x * CHUNK_SIZE_X + lx;
        int wz = pos.y * CHUNK_SIZE_Z + lz;
    
        int sx = (vertexOffset.x >= 0.0f) ? 1 : -1;
        int sy = (vertexOffset.y >= 0.0f) ? 1 : -1;
        int sz = (vertexOffset.z >= 0.0f) ? 1 : -1;
    
        bool side1 = false;
        bool side2 = false;
        bool corner = false;
    
        if (normal.y > 0.5f) {
            // Верхняя грань: проверяем блоки НАД
            side1 = isAOSolid(wx + sx, ly + 1, wz);
            side2 = isAOSolid(wx, ly + 1, wz + sz);
            corner = isAOSolid(wx + sx, ly + 1, wz + sz);
        } else if (normal.y < -0.5f) {
            // Нижняя грань: проверяем блоки ПОД
            side1 = isAOSolid(wx + sx, ly - 1, wz);
            side2 = isAOSolid(wx, ly - 1, wz + sz);
            corner = isAOSolid(wx + sx, ly - 1, wz + sz);
        } else if (normal.x > 0.5f) {
            // Правая грань
            side1 = isAOSolid(wx + 1, ly + sy, wz);
            side2 = isAOSolid(wx + 1, ly, wz + sz);
            corner = isAOSolid(wx + 1, ly + sy, wz + sz);
        } else if (normal.x < -0.5f) {
            // Левая грань
            side1 = isAOSolid(wx - 1, ly + sy, wz);
            side2 = isAOSolid(wx - 1, ly, wz + sz);
            corner = isAOSolid(wx - 1, ly + sy, wz + sz);
        } else if (normal.z > 0.5f) {
            // Передняя грань
            side1 = isAOSolid(wx + sx, ly, wz + 1);
            side2 = isAOSolid(wx, ly + sy, wz + 1);
            corner = isAOSolid(wx + sx, ly + sy, wz + 1);
        } else if (normal.z < -0.5f) {
            // Задняя грань
            side1 = isAOSolid(wx + sx, ly, wz - 1);
            side2 = isAOSolid(wx, ly + sy, wz - 1);
            corner = isAOSolid(wx + sx, ly + sy, wz - 1);
        }
    
        int occlusion = (side1 && side2) ? 3 : (int)side1 + (int)side2 + (int)corner;
        static const float aoLevels[4] = {1.0f, 0.93f, 0.78f, 0.64f};
        return aoLevels[occlusion];
    }

    // Sample the four light cells touching this specific face vertex.
    // The old side-face path averaged one fixed set of four cells for every
    // vertex, flattening light gradients on walls and complex geometry.
    float getVertexLight(int lx, int ly, int lz, const glm::vec3& normal, const glm::vec3& vertexOffset, const std::array<glm::ivec3,4>& neighborOffsets) {
        (void)neighborOffsets;
        int wx = pos.x * CHUNK_SIZE_X + lx;
        int wz = pos.y * CHUNK_SIZE_Z + lz;
        float ao = getVertexAO(lx, ly, lz, normal, vertexOffset);

        int baseX = wx + static_cast<int>(normal.x);
        int baseY = ly + static_cast<int>(normal.y);
        int baseZ = wz + static_cast<int>(normal.z);
        int ax = 0, ay = 0, az = 0;
        int bx = 0, by = 0, bz = 0;

        if (std::abs(normal.x) > 0.5f) {
            ay = vertexOffset.y >= 0.0f ? 1 : -1;
            bz = vertexOffset.z >= 0.0f ? 1 : -1;
        } else if (std::abs(normal.y) > 0.5f) {
            ax = vertexOffset.x >= 0.0f ? 1 : -1;
            bz = vertexOffset.z >= 0.0f ? 1 : -1;
        } else {
            ax = vertexOffset.x >= 0.0f ? 1 : -1;
            by = vertexOffset.y >= 0.0f ? 1 : -1;
        }

        if (baseY < 0) return 0.0f;
        if (baseY >= CHUNK_SIZE_Y) return normal.y > 0.5f ? ao : 0.0f;

        auto sample = [&](int ox, int oy, int oz) {
            const int sampleY = baseY + oy;
            const uint8_t sky = sampleY >= CHUNK_SIZE_Y
                ? static_cast<uint8_t>(MAX_LIGHT)
                : (sampleY < 0 ? 0 : getSkyLightAt(baseX + ox, sampleY, baseZ + oz));
            const uint8_t block = (sampleY < 0 || sampleY >= CHUNK_SIZE_Y)
                ? 0 : getBlockLightAt(baseX + ox, sampleY, baseZ + oz);
            float boostedBlock = glm::min(static_cast<float>(MAX_LIGHT), block * 1.1f);
            return glm::max(static_cast<float>(sky), boostedBlock) / static_cast<float>(MAX_LIGHT);
        };

        float light = (
            sample(0, 0, 0) +
            sample(ax, ay, az) +
            sample(bx, by, bz) +
            sample(ax + bx, ay + by, az + bz)
        ) * 0.25f;
        return light * ao;
    }

    float getWaterDepthFactor(int lx, int ly, int lz) const {
        int wx = pos.x * CHUNK_SIZE_X + lx;
        int wz = pos.y * CHUNK_SIZE_Z + lz;
        int depth = 0;
        for (int sy = ly; sy >= 0 && depth < 12; --sy) {
            if (getBlockAtForMesh(wx, sy, wz) != 5) break;
            ++depth;
        }
        return glm::clamp(static_cast<float>(depth) / 12.0f, 0.0f, 1.0f);
    }

    float getVertexBlockLight(int lx, int ly, int lz, const glm::vec3& normal, const glm::vec3& vertexOffset, const std::array<glm::ivec3,4>& neighborOffsets) {
        (void)neighborOffsets;
        int wx = pos.x * CHUNK_SIZE_X + lx;
        int wz = pos.y * CHUNK_SIZE_Z + lz;

        int baseX = wx + static_cast<int>(normal.x);
        int baseY = ly + static_cast<int>(normal.y);
        int baseZ = wz + static_cast<int>(normal.z);
        int ax = 0, ay = 0, az = 0;
        int bx = 0, by = 0, bz = 0;

        if (std::abs(normal.x) > 0.5f) {
            ay = vertexOffset.y >= 0.0f ? 1 : -1;
            bz = vertexOffset.z >= 0.0f ? 1 : -1;
        } else if (std::abs(normal.y) > 0.5f) {
            ax = vertexOffset.x >= 0.0f ? 1 : -1;
            bz = vertexOffset.z >= 0.0f ? 1 : -1;
        } else {
            ax = vertexOffset.x >= 0.0f ? 1 : -1;
            by = vertexOffset.y >= 0.0f ? 1 : -1;
        }

        auto sample = [&](int ox, int oy, int oz) {
            return static_cast<float>(getBlockLightAt(
                baseX + ox, baseY + oy, baseZ + oz
            )) / static_cast<float>(MAX_LIGHT);
        };

        return (
            sample(0, 0, 0) +
            sample(ax, ay, az) +
            sample(bx, by, bz) +
            sample(ax + bx, ay + by, az + bz)
        ) * 0.25f;
    }

    void buildMesh() {
        if (!data) return;
        hasCutoutAlpha = false;
        hasBlendedAlpha = false;
        for (int i=0; i<256; ++i) if (vao[i]) { glDeleteVertexArrays(1, &vao[i]); glDeleteBuffers(1, &vbo[i]); vao[i]=vbo[i]=0; vertexCount[i]=0; }
        if (grassOverlayVAO) { glDeleteVertexArrays(1, &grassOverlayVAO); grassOverlayVAO = 0; }
        if (grassOverlayVBO) { glDeleteBuffers(1, &grassOverlayVBO); grassOverlayVBO = 0; }
        grassOverlayVertexCount = 0;
        std::unordered_map<int, std::vector<float>> verticesPerType;
        std::vector<float> grassOverlayVertices;
        const float leftFace[] = { -0.5f,-0.5f,-0.5f, -0.5f,-0.5f,0.5f, -0.5f,0.5f,0.5f, -0.5f,0.5f,0.5f, -0.5f,0.5f,-0.5f, -0.5f,-0.5f,-0.5f };
        const float rightFace[] = { 0.5f,-0.5f,0.5f, 0.5f,-0.5f,-0.5f, 0.5f,0.5f,-0.5f, 0.5f,0.5f,-0.5f, 0.5f,0.5f,0.5f, 0.5f,-0.5f,0.5f };
        const float bottomFace[] = { -0.5f,-0.5f,-0.5f, 0.5f,-0.5f,-0.5f, 0.5f,-0.5f,0.5f, 0.5f,-0.5f,0.5f, -0.5f,-0.5f,0.5f, -0.5f,-0.5f,-0.5f };
        const float topFace[] = { -0.5f,0.5f,0.5f, 0.5f,0.5f,0.5f, 0.5f,0.5f,-0.5f, 0.5f,0.5f,-0.5f, -0.5f,0.5f,-0.5f, -0.5f,0.5f,0.5f };
        const float frontFace[] = { -0.5f,-0.5f,0.5f, 0.5f,-0.5f,0.5f, 0.5f,0.5f,0.5f, 0.5f,0.5f,0.5f, -0.5f,0.5f,0.5f, -0.5f,-0.5f,0.5f };
        const float backFace[] = { 0.5f,-0.5f,-0.5f, -0.5f,-0.5f,-0.5f, -0.5f,0.5f,-0.5f, -0.5f,0.5f,-0.5f, 0.5f,0.5f,-0.5f, 0.5f,-0.5f,-0.5f };
        const float baseUV[] = { 0,0, 1,0, 1,1, 1,1, 0,1, 0,0 };
    
        const std::array<std::array<glm::ivec3,4>,6> faceNeighborOffsets = {{
            { glm::ivec3(-1,0,0), glm::ivec3(-1,1,0), glm::ivec3(-1,0,1), glm::ivec3(-1,1,1) },
            { glm::ivec3(1,0,0), glm::ivec3(1,1,0), glm::ivec3(1,0,1), glm::ivec3(1,1,1) },
            { glm::ivec3(0,-1,0), glm::ivec3(1,-1,0), glm::ivec3(0,-1,1), glm::ivec3(1,-1,1) },
            { glm::ivec3(0,1,0), glm::ivec3(1,1,0), glm::ivec3(0,1,1), glm::ivec3(1,1,1) },
            { glm::ivec3(0,0,1), glm::ivec3(1,0,1), glm::ivec3(0,1,1), glm::ivec3(1,1,1) },
            { glm::ivec3(0,0,-1), glm::ivec3(1,0,-1), glm::ivec3(0,1,-1), glm::ivec3(1,1,-1) }
        }};
    
        for (int x=0; x<CHUNK_SIZE_X; ++x) for (int y=0; y<CHUNK_SIZE_Y; ++y) for (int z=0; z<CHUNK_SIZE_Z; ++z) {
            int type = getLocalBlock(x,y,z); if (type==0) continue;
            float ox = pos.x*CHUNK_SIZE_X + x, oy = y, oz = pos.y*CHUNK_SIZE_Z + z;
            
            // Получаем количество частей текстуры для этого типа блока
            int textureParts = 3; // По умолчанию
            auto btIt = blockTypes.find(type);
            if (btIt != blockTypes.end()) {
                textureParts = btIt->second.textureParts;
            }
            
            // Функция для получения UV-смещения и масштаба в зависимости от грани
            auto getUVForFace = [&](int faceIndex, float& uOff, float& uScale) {
                uScale = 1.0f / textureParts;
                
                if (textureParts == 3) {
                    // Стандарт: верх (0), бок (1), низ (2)
                    if (faceIndex == 3) uOff = 0.0f;           // Верх
                    else if (faceIndex == 2) uOff = 2.0f * uScale; // Низ
                    else uOff = uScale;                        // Боковые грани
                }
                else if (textureParts == 4) {
                    // Верх (0), бок1 (1), бок2 (2), низ (3)
                    if (faceIndex == 3) uOff = 0.0f;           // Верх
                    else if (faceIndex == 2) uOff = 3.0f * uScale; // Низ
                    else if (faceIndex == 0 || faceIndex == 1) // Лево/право
                        uOff = 1.0f * uScale;                  // Бок1
                    else                                        // Перед/зад
                        uOff = 2.0f * uScale;                  // Бок2
                }
                else if (textureParts == 6) {
                    // Верх (0), перед (1), право (2), зад (3), лево (4), низ (5)
                    switch(faceIndex) {
                        case 3: uOff = 0.0f; break;            // Верх
                        case 4: uOff = 1.0f * uScale; break;   // Перед
                        case 1: uOff = 2.0f * uScale; break;   // Право
                        case 5: uOff = 3.0f * uScale; break;   // Зад
                        case 0: uOff = 4.0f * uScale; break;   // Лево
                        case 2: uOff = 5.0f * uScale; break;   // Низ
                    }
                }
            };
            
            auto addFace = [&](const float* face, int faceIdx, std::vector<float>& out) {
                glm::vec3 normal;
                switch(faceIdx) {
                    case 0: normal = glm::vec3(-1,0,0); break;
                    case 1: normal = glm::vec3(1,0,0); break;
                    case 2: normal = glm::vec3(0,-1,0); break;
                    case 3: normal = glm::vec3(0,1,0); break;
                    case 4: normal = glm::vec3(0,0,1); break;
                    case 5: normal = glm::vec3(0,0,-1); break;
                }
                
                float uOff, uScale;
                getUVForFace(faceIdx, uOff, uScale);

                const bool isGrassTop = (type == BLOCK_GRASS && faceIdx == 3);
                const bool isGrassSide = (type == BLOCK_GRASS && faceIdx != 2 && faceIdx != 3);
                const bool isFoliage = (type == BLOCK_OAK_LEAVES);
                const glm::vec3 biomeColor = (isGrassTop || isGrassSide || isFoliage)
                    ? getBiomeTintColor(static_cast<int>(ox), static_cast<int>(oz), isFoliage)
                    : glm::vec3(1.0f);
                const glm::vec3 faceTint = (isGrassTop || isFoliage) ? biomeColor : glm::vec3(1.0f);

                auto pushVertex = [&](std::vector<float>& target, int i, float texU, float texV, const glm::vec3& tint, float normalOffset) {
                    glm::vec3 vertexOffset(face[i], face[i+1], face[i+2]);
                    target.push_back(face[i] + ox + normal.x * normalOffset);
                    target.push_back(face[i+1] + oy + normal.y * normalOffset);
                    target.push_back(face[i+2] + oz + normal.z * normalOffset);
                    target.push_back(texU);
                    target.push_back(texV);
                    target.push_back(normal.x);
                    target.push_back(normal.y);
                    target.push_back(normal.z);

                    float light = getVertexLight(x, y, z, normal, vertexOffset, faceNeighborOffsets[faceIdx]);
                    float blockLight = (type == 5)
                        ? getWaterDepthFactor(x, y, z)
                        : getVertexBlockLight(x, y, z, normal, vertexOffset, faceNeighborOffsets[faceIdx]);
                    target.push_back(light);
                    target.push_back(blockLight);
                    target.push_back(tint.r);
                    target.push_back(tint.g);
                    target.push_back(tint.b);
                };
                
                for (int i=0; i<18; i+=3) {
                    int uvIdx = (i/3)*2; 
                    float u = baseUV[uvIdx], v = baseUV[uvIdx+1];
                    
                    // Для боковых граней в 3-частевой текстуре переворачиваем V
                    if (textureParts == 3 && faceIdx != 2 && faceIdx != 3) {
                        v = 1.0f - v;
                    }
                    
                    pushVertex(out, i, uOff + u * uScale, v, faceTint, 0.0f);
                    if (isGrassSide && grassSideOverlayTexture != 0) {
                        pushVertex(grassOverlayVertices, i, u, v, biomeColor, 0.006f);
                    }
                }
            };
            
            std::vector<float>& verts = verticesPerType[type];
            auto shouldRenderFace = [&](int neighbor) {
                if (neighbor == BLOCK_UNKNOWN) return false;
                if (type == 5) return neighbor != 5 && !isOpaque(neighbor);
                if (neighbor == 0 || neighbor == 5) return true;

                bool currentAlpha = isAlphaBlock(type);
                bool neighborAlpha = isAlphaBlock(neighbor);
                if (currentAlpha) {
                    // Листва/alpha рядом с непрозрачным блоком не должна рисовать спрятанную
                    // внутреннюю сторону: это убирает лишнюю геометрию и мерцание на контактах.
                    if (isOpaque(neighbor) && !neighborAlpha) return false;
                    // Одинаковые alpha-блоки используют свой режим: листва рисует внутренние грани,
                    // стекло скрывает их. Разные alpha-блоки (например листва рядом со стеклом)
                    // должны видеть грани друг друга, иначе часть текстуры пропадает.
                    if (neighbor == type) return blockDrawsSameAlphaFaces[type];
                    return true;
                }

                // Твёрдый блок должен быть виден за стеклом/листвой, поэтому его грань
                // рисуется рядом с alpha-блоком, но не рядом с другим твёрдым блоком.
                return neighborAlpha;
            };

            int neighbor;
            neighbor=getBlockAtForMesh(ox-1,oy,oz); if(shouldRenderFace(neighbor)) addFace(leftFace,0,verts);
            neighbor=getBlockAtForMesh(ox+1,oy,oz); if(shouldRenderFace(neighbor)) addFace(rightFace,1,verts);
            neighbor=getBlockAtForMesh(ox,oy,oz+1); if(shouldRenderFace(neighbor)) addFace(frontFace,4,verts);
            neighbor=getBlockAtForMesh(ox,oy,oz-1); if(shouldRenderFace(neighbor)) addFace(backFace,5,verts);
            neighbor=getBlockAtForMesh(ox,oy+1,oz); if(shouldRenderFace(neighbor)) addFace(topFace,3,verts);
            neighbor=getBlockAtForMesh(ox,oy-1,oz); if(shouldRenderFace(neighbor)) addFace(bottomFace,2,verts);
        }
        for (auto& [type, verts] : verticesPerType) {
            if (verts.empty()) continue;
            glGenVertexArrays(1, &vao[type]); glGenBuffers(1, &vbo[type]);
            glBindVertexArray(vao[type]); glBindBuffer(GL_ARRAY_BUFFER, vbo[type]);
            glBufferData(GL_ARRAY_BUFFER, verts.size()*sizeof(float), verts.data(), GL_STATIC_DRAW);
            glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,WORLD_VERTEX_FLOATS*sizeof(float),(void*)0); glEnableVertexAttribArray(0);
            glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,WORLD_VERTEX_FLOATS*sizeof(float),(void*)(3*sizeof(float))); glEnableVertexAttribArray(1);
            glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,WORLD_VERTEX_FLOATS*sizeof(float),(void*)(5*sizeof(float))); glEnableVertexAttribArray(2);
            glVertexAttribPointer(3,1,GL_FLOAT,GL_FALSE,WORLD_VERTEX_FLOATS*sizeof(float),(void*)(8*sizeof(float))); glEnableVertexAttribArray(3);
            glVertexAttribPointer(4,1,GL_FLOAT,GL_FALSE,WORLD_VERTEX_FLOATS*sizeof(float),(void*)(9*sizeof(float))); glEnableVertexAttribArray(4);
            glVertexAttribPointer(5,3,GL_FLOAT,GL_FALSE,WORLD_VERTEX_FLOATS*sizeof(float),(void*)(10*sizeof(float))); glEnableVertexAttribArray(5);
            vertexCount[type] = verts.size() / WORLD_VERTEX_FLOATS;
            if (isAlphaBlock(type)) {
                if (blockDrawsSameAlphaFaces[type]) hasCutoutAlpha = true;
                else hasBlendedAlpha = true;
            }
        }
        if (!grassOverlayVertices.empty()) {
            glGenVertexArrays(1, &grassOverlayVAO);
            glGenBuffers(1, &grassOverlayVBO);
            glBindVertexArray(grassOverlayVAO);
            glBindBuffer(GL_ARRAY_BUFFER, grassOverlayVBO);
            glBufferData(GL_ARRAY_BUFFER, grassOverlayVertices.size()*sizeof(float), grassOverlayVertices.data(), GL_STATIC_DRAW);
            glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,WORLD_VERTEX_FLOATS*sizeof(float),(void*)0); glEnableVertexAttribArray(0);
            glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,WORLD_VERTEX_FLOATS*sizeof(float),(void*)(3*sizeof(float))); glEnableVertexAttribArray(1);
            glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,WORLD_VERTEX_FLOATS*sizeof(float),(void*)(5*sizeof(float))); glEnableVertexAttribArray(2);
            glVertexAttribPointer(3,1,GL_FLOAT,GL_FALSE,WORLD_VERTEX_FLOATS*sizeof(float),(void*)(8*sizeof(float))); glEnableVertexAttribArray(3);
            glVertexAttribPointer(4,1,GL_FLOAT,GL_FALSE,WORLD_VERTEX_FLOATS*sizeof(float),(void*)(9*sizeof(float))); glEnableVertexAttribArray(4);
            glVertexAttribPointer(5,3,GL_FLOAT,GL_FALSE,WORLD_VERTEX_FLOATS*sizeof(float),(void*)(10*sizeof(float))); glEnableVertexAttribArray(5);
            grassOverlayVertexCount = grassOverlayVertices.size() / WORLD_VERTEX_FLOATS;
        }
        meshReady = true;
        alphaChunksCacheValid = false;
        waterChunksCacheValid = false;
    }

    void render() {
        if (!data || !meshReady) return;
        glUniform1i(u_useBiomeTint_location, 1);
        for (int type=0; type<256; ++type) {
            if (type==5 || !vao[type] || isAlphaBlock(type)) continue;
            auto it = blockTypes.find(type); if (it==blockTypes.end()) continue;
            glUniform1i(u_isWater_location, 0);
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, it->second.textureID);
            glBindVertexArray(vao[type]); glDrawArrays(GL_TRIANGLES, 0, vertexCount[type]);
        }
    }

    void renderGrassOverlay() {
        if (!meshReady || !grassOverlayVAO || !grassSideOverlayTexture || grassOverlayVertexCount == 0) return;
        glUniform1i(u_useBiomeTint_location, 1);
        glUniform1i(u_isWater_location, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, grassSideOverlayTexture);
        glBindVertexArray(grassOverlayVAO);
        glDrawArrays(GL_TRIANGLES, 0, grassOverlayVertexCount);
    }
    void renderAlphaBlocks(bool drawSameTypeFacesPass) {
        if (!data || !meshReady) return;
        glUniform1i(u_useBiomeTint_location, 1);
        for (int type=0; type<256; ++type) {
            if (type==5 || !vao[type] || !isAlphaBlock(type)) continue;
            if (blockDrawsSameAlphaFaces[type] != drawSameTypeFacesPass) continue;
            auto it = blockTypes.find(type); if (it==blockTypes.end()) continue;
            glUniform1i(u_isWater_location, 0);
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, it->second.textureID);
            glBindVertexArray(vao[type]); glDrawArrays(GL_TRIANGLES, 0, vertexCount[type]);
        }
    }
    void renderWater() {
        if (!meshReady || !vao[5]) return;
        GLboolean cullWasEnabled = glIsEnabled(GL_CULL_FACE);
        if (cullWasEnabled) glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE);
        glUniform1i(u_useBiomeTint_location, 0);
        glUniform1i(u_isWater_location, 1);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, blockTypes[5].textureID);
        glBindVertexArray(vao[5]); glDrawArrays(GL_TRIANGLES, 0, vertexCount[5]);
        glDepthMask(GL_TRUE); glDisable(GL_BLEND);
        if (cullWasEnabled) glEnable(GL_CULL_FACE);
    }
    void saveAsync() {
        if (!dirty || !data) return; dirty = false;
        auto blocksCopy = data->blocks;
        auto skyCopy = data->skyLight;
        auto blockCopy = data->blockLight;
        glm::ivec2 posCopy = pos;
        fs::path chunksPathCopy = getCurrentChunksPath();
        std::thread([chunksPathCopy, posCopy, blocksCopy, skyCopy, blockCopy]() {
            saveChunkToFile(chunksPathCopy, posCopy, blocksCopy, skyCopy, blockCopy);
        }).detach();
    }
};

void rebuildBlockLightRegion(const LightRegion& rawRegion) {
    LightRegion region = rawRegion;
    region.minY = std::max(0, region.minY);
    region.maxY = std::min(CHUNK_SIZE_Y - 1, region.maxY);

    if (region.minY > region.maxY) return;

    for (int x = region.minX; x <= region.maxX; ++x) {
        for (int y = region.minY; y <= region.maxY; ++y) {
            for (int z = region.minZ; z <= region.maxZ; ++z) {
                setBlockLightAt(x, y, z, 0);
            }
        }
    }

    int sourceMinX = region.minX - maxBlockLightRadius;
    int sourceMaxX = region.maxX + maxBlockLightRadius;
    int sourceMinY = std::max(0, region.minY - maxBlockLightRadius);
    int sourceMaxY = std::min(CHUNK_SIZE_Y - 1, region.maxY + maxBlockLightRadius);
    int sourceMinZ = region.minZ - maxBlockLightRadius;
    int sourceMaxZ = region.maxZ + maxBlockLightRadius;

    for (int x = sourceMinX; x <= sourceMaxX; ++x) {
        for (int y = sourceMinY; y <= sourceMaxY; ++y) {
            for (int z = sourceMinZ; z <= sourceMaxZ; ++z) {
                int blockId = getBlockAt(x, y, z);
                int radius = (blockId >= 0 && blockId < 256) ? blockLightEmission[blockId] : 0;
                if (radius > 0) {
                    addBlockLightInRegion(x, y, z, static_cast<uint8_t>(radius), region);
                }
            }
        }
    }
}

void updateBlockLightIncremental(int x, int y, int z, int oldEmission, int newEmission) {
    pendingBlockLightChanges.push({x, y, z, oldEmission, newEmission});
}

void processPendingBlockLightUpdates(int maxNodesPerFrame) {
    if (maxNodesPerFrame <= 0) return;

    static const int dirs[6][3] = {
        {1,0,0}, {-1,0,0},
        {0,1,0}, {0,-1,0},
        {0,0,1}, {0,0,-1}
    };

    int processedNodes = 0;
    while (processedNodes < maxNodesPerFrame) {
        if (!activeBlockLightUpdate.active) {
            if (pendingBlockLightChanges.empty()) break;

            BlockLightChange change = pendingBlockLightChanges.front();
            pendingBlockLightChanges.pop();

            activeBlockLightUpdate = BlockLightUpdateJob{};
            activeBlockLightUpdate.active = true;
            activeBlockLightUpdate.x = change.x;
            activeBlockLightUpdate.y = change.y;
            activeBlockLightUpdate.z = change.z;
            activeBlockLightUpdate.oldEmission = change.oldEmission;
            activeBlockLightUpdate.newEmission = change.newEmission;
            activeBlockLightUpdate.changedRegion = {
                change.x, change.x, change.y, change.y, change.z, change.z
            };

            if (change.oldEmission > 0) {
                uint8_t startLight = std::max<uint8_t>(
                    getBlockLightAt(change.x, change.y, change.z),
                    static_cast<uint8_t>(std::min(change.oldEmission, MAX_LIGHT))
                );
                setBlockLightAt(change.x, change.y, change.z, 0);
                activeBlockLightUpdate.hasChanges = true;
                activeBlockLightUpdate.removalQueue.push({
                    change.x, change.y, change.z, startLight
                });
            } else {
                activeBlockLightUpdate.removing = false;
                if (change.newEmission > 0) {
                    uint8_t sourceLight = static_cast<uint8_t>(std::min(change.newEmission, MAX_LIGHT));
                    setBlockLightAt(change.x, change.y, change.z, sourceLight);
                    activeBlockLightUpdate.hasChanges = true;
                    activeBlockLightUpdate.addQueue.push({
                        change.x, change.y, change.z,
                        change.x, change.y, change.z,
                        change.newEmission, sourceLight
                    });
                }
            }
        }

        BlockLightUpdateJob& job = activeBlockLightUpdate;

        if (job.removing && job.removalQueue.empty()) {
            job.removing = false;
            if (job.newEmission > 0) {
                uint8_t sourceLight = static_cast<uint8_t>(std::min(job.newEmission, MAX_LIGHT));
                setBlockLightAt(job.x, job.y, job.z, sourceLight);
                job.hasChanges = true;
                job.addQueue.push({
                    job.x, job.y, job.z, job.x, job.y, job.z,
                    job.newEmission, sourceLight
                });
            }
        }

        if (job.removing && !job.removalQueue.empty()) {
            BlockLightRemovalNode node = job.removalQueue.front();
            job.removalQueue.pop();
            ++processedNodes;

            for (int i = 0; i < 6; ++i) {
                int nx = node.x + dirs[i][0];
                int ny = node.y + dirs[i][1];
                int nz = node.z + dirs[i][2];
                if (ny < 0 || ny >= CHUNK_SIZE_Y) continue;

                uint8_t neighborLight = getBlockLightAt(nx, ny, nz);
                if (neighborLight == 0) continue;

                int blockId = getBlockAt(nx, ny, nz);
                int emission = (blockId >= 0 && blockId < 256)
                    ? blockLightEmission[blockId] : 0;

                if (emission > 0 && neighborLight <= emission) {
                    job.addQueue.push({
                        nx, ny, nz, nx, ny, nz, emission,
                        static_cast<uint8_t>(std::min(emission, MAX_LIGHT))
                    });
                    continue;
                }

                if (neighborLight < node.light) {
                    setBlockLightAt(nx, ny, nz, 0);
                    job.hasChanges = true;
                    job.changedRegion.minX = std::min(job.changedRegion.minX, nx);
                    job.changedRegion.maxX = std::max(job.changedRegion.maxX, nx);
                    job.changedRegion.minY = std::min(job.changedRegion.minY, ny);
                    job.changedRegion.maxY = std::max(job.changedRegion.maxY, ny);
                    job.changedRegion.minZ = std::min(job.changedRegion.minZ, nz);
                    job.changedRegion.maxZ = std::max(job.changedRegion.maxZ, nz);
                    job.removalQueue.push({nx, ny, nz, neighborLight});
                } else {
                    job.addQueue.push({
                        nx, ny, nz, nx, ny, nz,
                        neighborLight, neighborLight
                    });
                }
            }
            continue;
        }

        if (!job.removing && !job.addQueue.empty()) {
            LightNode node = job.addQueue.front();
            job.addQueue.pop();
            ++processedNodes;

            if (node.light > 1) {
                for (int i = 0; i < 6; ++i) {
                    int nx = node.x + dirs[i][0];
                    int ny = node.y + dirs[i][1];
                    int nz = node.z + dirs[i][2];
                    if (ny < 0 || ny >= CHUNK_SIZE_Y) continue;

                    int blockId = getBlockAt(nx, ny, nz);
                    int opacity = getLightOpacity(blockId);
                    if (opacity > MAX_LIGHT) continue;

                    int attenuation = std::max(1, opacity);
                    if (node.light <= attenuation) continue;
                    uint8_t propagatedLight = static_cast<uint8_t>(node.light - attenuation);
                    uint8_t current = getBlockLightAt(nx, ny, nz);

                    if (propagatedLight > current) {
                        setBlockLightAt(nx, ny, nz, propagatedLight);
                        job.hasChanges = true;
                        job.changedRegion.minX = std::min(job.changedRegion.minX, nx);
                        job.changedRegion.maxX = std::max(job.changedRegion.maxX, nx);
                        job.changedRegion.minY = std::min(job.changedRegion.minY, ny);
                        job.changedRegion.maxY = std::max(job.changedRegion.maxY, ny);
                        job.changedRegion.minZ = std::min(job.changedRegion.minZ, nz);
                        job.changedRegion.maxZ = std::max(job.changedRegion.maxZ, nz);
                        job.addQueue.push({
                            nx, ny, nz, node.sourceX, node.sourceY,
                            node.sourceZ, node.radius, propagatedLight
                        });
                    }
                }
            }
            continue;
        }

        if (job.hasChanges) {
            job.changedRegion.minY = 0;
            job.changedRegion.maxY = CHUNK_SIZE_Y - 1;
            scheduleChunkMeshRebuildRegion(job.changedRegion);
        }
        activeBlockLightUpdate = BlockLightUpdateJob{};
    }
}
void scheduleBlockLightRegionRebuild(const LightRegion& rawRegion) {
    LightRegion region = rawRegion;
    region.minY = std::max(0, region.minY);
    region.maxY = std::min(CHUNK_SIZE_Y - 1, region.maxY);
    if (region.minY > region.maxY) return;

    // Merge overlapping queued regions from rapid consecutive block edits.
    if (!pendingBlockLightRegionRebuilds.empty()) {
        LightRegion& pending = pendingBlockLightRegionRebuilds.back();
        const bool overlaps =
            region.minX <= pending.maxX + 1 && region.maxX + 1 >= pending.minX &&
            region.minY <= pending.maxY + 1 && region.maxY + 1 >= pending.minY &&
            region.minZ <= pending.maxZ + 1 && region.maxZ + 1 >= pending.minZ;
        if (overlaps) {
            pending.minX = std::min(pending.minX, region.minX);
            pending.maxX = std::max(pending.maxX, region.maxX);
            pending.minY = std::min(pending.minY, region.minY);
            pending.maxY = std::max(pending.maxY, region.maxY);
            pending.minZ = std::min(pending.minZ, region.minZ);
            pending.maxZ = std::max(pending.maxZ, region.maxZ);
            return;
        }
    }
    pendingBlockLightRegionRebuilds.push(region);
}

void processPendingBlockLightRegionRebuilds(int maxWorkPerFrame) {
    if (maxWorkPerFrame <= 0) return;
    // Keep light-emitter changes ordered ahead of opacity-region rebuilds.
    if (activeBlockLightUpdate.active || !pendingBlockLightChanges.empty()) return;

    static const int dirs[6][3] = {
        {1,0,0}, {-1,0,0},
        {0,1,0}, {0,-1,0},
        {0,0,1}, {0,0,-1}
    };

    int processed = 0;
    while (processed < maxWorkPerFrame) {
        if (!activeBlockLightRegionRebuild.active) {
            if (pendingBlockLightRegionRebuilds.empty()) break;

            activeBlockLightRegionRebuild = BlockLightRegionRebuildJob{};
            BlockLightRegionRebuildJob& next = activeBlockLightRegionRebuild;
            next.active = true;
            next.region = pendingBlockLightRegionRebuilds.front();
            pendingBlockLightRegionRebuilds.pop();
            next.x = next.region.minX;
            next.y = next.region.minY;
            next.z = next.region.minZ;
            next.sourceMinX = next.region.minX - maxBlockLightRadius;
            next.sourceMaxX = next.region.maxX + maxBlockLightRadius;
            next.sourceMinY = std::max(0, next.region.minY - maxBlockLightRadius);
            next.sourceMaxY = std::min(CHUNK_SIZE_Y - 1, next.region.maxY + maxBlockLightRadius);
            next.sourceMinZ = next.region.minZ - maxBlockLightRadius;
            next.sourceMaxZ = next.region.maxZ + maxBlockLightRadius;
        }

        BlockLightRegionRebuildJob& job = activeBlockLightRegionRebuild;
        const LightRegion& region = job.region;

        if (job.stage == 0) {
            // Clear previous light incrementally.
            if (getBlockLightAt(job.x, job.y, job.z) > 0) {
                setBlockLightAt(job.x, job.y, job.z, 0);
                job.hasChanges = true;
            }
            ++job.z;
            if (job.z > region.maxZ) {
                job.z = region.minZ;
                ++job.y;
                if (job.y > region.maxY) {
                    job.y = region.minY;
                    ++job.x;
                    if (job.x > region.maxX) {
                        job.stage = 1;
                        job.x = job.sourceMinX;
                        job.y = job.sourceMinY;
                        job.z = job.sourceMinZ;
                    }
                }
            }
            ++processed;
            continue;
        }

        if (job.stage == 1) {
            // Collect all emitters that can contribute light to this region.
            int blockId = getBlockAt(job.x, job.y, job.z);
            int radius = (blockId >= 0 && blockId < 256) ? blockLightEmission[blockId] : 0;
            if (radius > 0) {
                uint8_t sourceLight = static_cast<uint8_t>(std::min(radius, MAX_LIGHT));
                if (isInsideLightRegion(region, job.x, job.y, job.z) &&
                    sourceLight > getBlockLightAt(job.x, job.y, job.z)) {
                    setBlockLightAt(job.x, job.y, job.z, sourceLight);
                    job.hasChanges = true;
                }
                job.addQueue.push({
                    job.x, job.y, job.z, job.x, job.y, job.z, radius, sourceLight
                });
            }

            ++job.z;
            if (job.z > job.sourceMaxZ) {
                job.z = job.sourceMinZ;
                ++job.y;
                if (job.y > job.sourceMaxY) {
                    job.y = job.sourceMinY;
                    ++job.x;
                    if (job.x > job.sourceMaxX) job.stage = 2;
                }
            }
            ++processed;
            continue;
        }

        if (job.stage == 2 && !job.addQueue.empty()) {
            LightNode node = job.addQueue.front();
            job.addQueue.pop();
            if (node.light > 1) {
                for (int i = 0; i < 6; ++i) {
                    int nx = node.x + dirs[i][0];
                    int ny = node.y + dirs[i][1];
                    int nz = node.z + dirs[i][2];
                    if (!isInsideLightRegion(region, nx, ny, nz)) continue;
                    if (ny < 0 || ny >= CHUNK_SIZE_Y) continue;

                    int blockId = getBlockAt(nx, ny, nz);
                    int opacity = getLightOpacity(blockId);
                    if (opacity > MAX_LIGHT) continue;
                    int attenuation = std::max(1, opacity);
                    if (node.light <= attenuation) continue;

                    uint8_t propagated = static_cast<uint8_t>(node.light - attenuation);
                    if (propagated > getBlockLightAt(nx, ny, nz)) {
                        setBlockLightAt(nx, ny, nz, propagated);
                        job.hasChanges = true;
                        job.addQueue.push({
                            nx, ny, nz, node.sourceX, node.sourceY,
                            node.sourceZ, node.radius, propagated
                        });
                    }
                }
            }
            ++processed;
            continue;
        }

        if (job.stage == 2 && job.addQueue.empty()) {
            if (job.hasChanges) {
                LightRegion changedRegion = job.region;
                changedRegion.minY = 0;
                changedRegion.maxY = CHUNK_SIZE_Y - 1;
                scheduleChunkMeshRebuildRegion(changedRegion);
            }
            activeBlockLightRegionRebuild = BlockLightRegionRebuildJob{};
        }
    }
}

void rebuildSkyLightRegion(const LightRegion& rawRegion) {
    LightRegion region = rawRegion;
    region.minY = std::max(0, region.minY);
    region.maxY = std::min(CHUNK_SIZE_Y - 1, region.maxY);
    if (region.minY > region.maxY) return;

    for (int x = region.minX; x <= region.maxX; ++x) {
        for (int z = region.minZ; z <= region.maxZ; ++z) {
            for (int y = region.minY; y <= region.maxY; ++y) {
                setSkyLightAt(x, y, z, 0);
            }
        }
    }

    std::queue<LightNode> queue;
    for (int x = region.minX; x <= region.maxX; ++x) {
        for (int z = region.minZ; z <= region.maxZ; ++z) {
            bool blockedAbove = false;
            for (int y = CHUNK_SIZE_Y - 1; y >= 0; --y) {
                int blockId = getBlockAt(x, y, z);
                if (isOpaque(blockId)) {
                    blockedAbove = true;
                    if (isInsideLightRegion(region, x, y, z)) {
                        setSkyLightAt(x, y, z, 0);
                    }
                    continue;
                }

                if (!blockedAbove && isInsideLightRegion(region, x, y, z)) {
                    setSkyLightAt(x, y, z, static_cast<uint8_t>(MAX_LIGHT));
                    queue.push({x, y, z, x, y, z, MAX_LIGHT, static_cast<uint8_t>(MAX_LIGHT)});
                }
            }
        }
    }

    const int dirs[6][3] = {
        {1,0,0}, {-1,0,0},
        {0,1,0}, {0,-1,0},
        {0,0,1}, {0,0,-1}
    };

    const int MAX_ITERATIONS = 250000;
    int iterations = 0;
    while (!queue.empty() && iterations < MAX_ITERATIONS) {
        ++iterations;
        LightNode node = queue.front();
        queue.pop();

        for (int i = 0; i < 6; ++i) {
            int nx = node.x + dirs[i][0];
            int ny = node.y + dirs[i][1];
            int nz = node.z + dirs[i][2];

            if (!isInsideLightRegion(region, nx, ny, nz)) continue;
            if (ny < 0 || ny >= CHUNK_SIZE_Y) continue;

            int blockId = getBlockAt(nx, ny, nz);
            int opacity = getLightOpacity(blockId);
            if (opacity > MAX_LIGHT) continue;

            int attenuation = opacity;
            if (dirs[i][1] == -1 && dirs[i][0] == 0 && dirs[i][2] == 0 && opacity == 0 && node.light == MAX_LIGHT) {
                attenuation = 0;
            } else {
                attenuation = std::max(1, attenuation);
            }

            if (node.light <= attenuation) continue;
            uint8_t newLight = static_cast<uint8_t>(node.light - attenuation);
            if (newLight > getSkyLightAt(nx, ny, nz)) {
                setSkyLightAt(nx, ny, nz, newLight);
                queue.push({nx, ny, nz, node.sourceX, node.sourceY, node.sourceZ, node.radius, newLight});
            }
        }
    }
}

// Глобальные функции доступа к свету (реализация)
uint8_t getSkyLightAt(int wx, int wy, int wz) {
    if (wy < 0 || wy >= CHUNK_SIZE_Y) return 0;
    int cx = (wx >= 0) ? wx / CHUNK_SIZE_X : (wx - CHUNK_SIZE_X + 1) / CHUNK_SIZE_X;
    int cz = (wz >= 0) ? wz / CHUNK_SIZE_Z : (wz - CHUNK_SIZE_Z + 1) / CHUNK_SIZE_Z;
    auto it = loadedChunks.find({cx, cz});
    if (it != loadedChunks.end()) {
        int lx = wx - cx * CHUNK_SIZE_X;
        int lz = wz - cz * CHUNK_SIZE_Z;
        return it->second.getLocalSkyLight(lx, wy, lz);
    }
    return 0;
}
uint8_t getBlockLightAt(int wx, int wy, int wz) {
    if (wy < 0 || wy >= CHUNK_SIZE_Y) return 0;
    int cx = (wx >= 0) ? wx / CHUNK_SIZE_X : (wx - CHUNK_SIZE_X + 1) / CHUNK_SIZE_X;
    int cz = (wz >= 0) ? wz / CHUNK_SIZE_Z : (wz - CHUNK_SIZE_Z + 1) / CHUNK_SIZE_Z;
    auto it = loadedChunks.find({cx, cz});
    if (it != loadedChunks.end()) {
        int lx = wx - cx * CHUNK_SIZE_X;
        int lz = wz - cz * CHUNK_SIZE_Z;
        return it->second.getLocalBlockLight(lx, wy, lz);
    }
    return 0;
}
void setSkyLightAt(int wx, int wy, int wz, uint8_t value) {
    if (wy < 0 || wy >= CHUNK_SIZE_Y) return;
    int cx = (wx >= 0) ? wx / CHUNK_SIZE_X : (wx - CHUNK_SIZE_X + 1) / CHUNK_SIZE_X;
    int cz = (wz >= 0) ? wz / CHUNK_SIZE_Z : (wz - CHUNK_SIZE_Z + 1) / CHUNK_SIZE_Z;
    auto it = loadedChunks.find({cx, cz});
    if (it != loadedChunks.end()) {
        int lx = wx - cx * CHUNK_SIZE_X;
        int lz = wz - cz * CHUNK_SIZE_Z;
        it->second.setLocalSkyLight(lx, wy, lz, value);
        // Не скрываем весь чанк на кадр при пересчёте света: ближайшие меши
        // перестраиваются явно после изменения блока.
    }
}
void setBlockLightAt(int wx, int wy, int wz, uint8_t value) {
    if (wy < 0 || wy >= CHUNK_SIZE_Y) return;
    int cx = (wx >= 0) ? wx / CHUNK_SIZE_X : (wx - CHUNK_SIZE_X + 1) / CHUNK_SIZE_X;
    int cz = (wz >= 0) ? wz / CHUNK_SIZE_Z : (wz - CHUNK_SIZE_Z + 1) / CHUNK_SIZE_Z;
    auto it = loadedChunks.find({cx, cz});
    if (it != loadedChunks.end()) {
        int lx = wx - cx * CHUNK_SIZE_X;
        int lz = wz - cz * CHUNK_SIZE_Z;
        it->second.setLocalBlockLight(lx, wy, lz, value);
        // Не сбрасываем meshReady здесь, иначе при установке/ломании блока
        // на время пропадают целые чанки, затронутые областью освещения.
    }
}

int getBlockAtForMesh(int wx, int wy, int wz) {
    if (wy<0 || wy>=CHUNK_SIZE_Y) return 0;
    int cx = (wx>=0) ? wx/CHUNK_SIZE_X : (wx-CHUNK_SIZE_X+1)/CHUNK_SIZE_X;
    int cz = (wz>=0) ? wz/CHUNK_SIZE_Z : (wz-CHUNK_SIZE_Z+1)/CHUNK_SIZE_Z;
    if (lastChunkForMesh && lastChunkCoordsForMesh.x==cx && lastChunkCoordsForMesh.y==cz) {
        int lx = wx - cx*CHUNK_SIZE_X, lz = wz - cz*CHUNK_SIZE_Z;
        if (lx>=0&&lx<CHUNK_SIZE_X && lz>=0&&lz<CHUNK_SIZE_Z) return lastChunkForMesh->getLocalBlock(lx,wy,lz);
        return BLOCK_UNKNOWN;
    }
    auto it = loadedChunks.find({cx,cz});
    if (it != loadedChunks.end()) {
        lastChunkForMesh = &it->second; lastChunkCoordsForMesh = {cx,cz};
        int lx = wx - cx*CHUNK_SIZE_X, lz = wz - cz*CHUNK_SIZE_Z;
        if (lx>=0&&lx<CHUNK_SIZE_X && lz>=0&&lz<CHUNK_SIZE_Z) return it->second.getLocalBlock(lx,wy,lz);
    }
    return BLOCK_UNKNOWN;
}
int getBlockAt(int wx, int wy, int wz) {
    if (wy<0||wy>=CHUNK_SIZE_Y) return 0;
    int cx = (wx>=0) ? wx/CHUNK_SIZE_X : (wx-CHUNK_SIZE_X+1)/CHUNK_SIZE_X;
    int cz = (wz>=0) ? wz/CHUNK_SIZE_Z : (wz-CHUNK_SIZE_Z+1)/CHUNK_SIZE_Z;
    auto it = loadedChunks.find({cx,cz}); if (it==loadedChunks.end()) return 0;
    int lx = wx - cx*CHUNK_SIZE_X, lz = wz - cz*CHUNK_SIZE_Z;
    return it->second.getLocalBlock(lx,wy,lz);
}

int getBlockAtPoint(const glm::vec3& point) {
    // Blocks are centered on integer coordinates and occupy
    // [coord - 0.5; coord + 0.5]. floor(worldCoord) can therefore select
    // a neighboring wall block when the player is pressed against a side.
    return getBlockAt(
        static_cast<int>(std::floor(point.x + 0.5f)),
        static_cast<int>(std::floor(point.y + 0.5f)),
        static_cast<int>(std::floor(point.z + 0.5f))
    );
}

int getBlockUnderCamera(const glm::vec3& cameraPosition, const glm::vec3& feetPosition) {
    glm::vec3 samplePoint(cameraPosition.x, feetPosition.y - 0.1f, cameraPosition.z);
    return getBlockAtPoint(samplePoint);
}

bool chunkDataNeedsBlockLightRebuild(const std::shared_ptr<ChunkData>& data) {
    if (!data || maxBlockLightRadius <= 0) return false;

    bool hasEmitter = false;
    bool hasSpreadLight = false;
    for (int idx = 0; idx < CHUNK_VOLUME; ++idx) {
        int blockId = data->blocks[idx];
        int emission = (blockId >= 0 && blockId < 256) ? blockLightEmission[blockId] : 0;
        if (emission > 0) hasEmitter = true;
        if (data->blockLight[idx] > emission) {
            hasSpreadLight = true;
            break;
        }
    }

    return hasEmitter && !hasSpreadLight;
}

void scheduleBlockLightRebuild(const glm::ivec2& chunkPos) {
    if (queuedBlockLightRebuildChunks.insert(chunkPos).second) {
        pendingBlockLightRebuildChunks.push(chunkPos);
    }
}

void processPendingBlockLightRebuilds(int maxPerFrame) {
    int processed = 0;
    while (processed < maxPerFrame && !pendingBlockLightRebuildChunks.empty()) {
        glm::ivec2 chunkPos = pendingBlockLightRebuildChunks.front();
        pendingBlockLightRebuildChunks.pop();
        queuedBlockLightRebuildChunks.erase(chunkPos);

        auto loadedIt = loadedChunks.find(chunkPos);
        if (loadedIt == loadedChunks.end() || !loadedIt->second.data) continue;

        loadedIt->second.meshReady = false;
        loadedIt->second.invalidateNeighbors();
        rebuildBlockLightAroundChunk(chunkPos.x, chunkPos.y);
        ++processed;
    }
}
void setBlockAt(int wx, int wy, int wz, int type) {
    if (wy<0||wy>=CHUNK_SIZE_Y) return;
    int cx = (wx>=0) ? wx/CHUNK_SIZE_X : (wx-CHUNK_SIZE_X+1)/CHUNK_SIZE_X;
    int cz = (wz>=0) ? wz/CHUNK_SIZE_Z : (wz-CHUNK_SIZE_Z+1)/CHUNK_SIZE_Z;
    auto it = loadedChunks.find({cx,cz}); if (it==loadedChunks.end()) return;
    int lx = wx - cx*CHUNK_SIZE_X, lz = wz - cz*CHUNK_SIZE_Z;
    int oldType = it->second.getLocalBlock(lx, wy, lz);
    const int oldOpacity = getLightOpacity(oldType);
    const int newOpacity = getLightOpacity(type);
    const int oldEmission = (oldType >= 0 && oldType < 256) ? blockLightEmission[oldType] : 0;
    const int newEmission = (type >= 0 && type < 256) ? blockLightEmission[type] : 0;
    bool skyLightRelevant = oldOpacity != newOpacity && (
        getSkyLightAt(wx, wy, wz) > 0 ||
        getSkyLightAt(wx + 1, wy, wz) > 0 || getSkyLightAt(wx - 1, wy, wz) > 0 ||
        getSkyLightAt(wx, wy + 1, wz) > 0 || getSkyLightAt(wx, wy - 1, wz) > 0 ||
        getSkyLightAt(wx, wy, wz + 1) > 0 || getSkyLightAt(wx, wy, wz - 1) > 0
    );
    bool blockLightRelevant = oldOpacity != newOpacity && (
        getBlockLightAt(wx, wy, wz) > 0 ||
        getBlockLightAt(wx + 1, wy, wz) > 0 || getBlockLightAt(wx - 1, wy, wz) > 0 ||
        getBlockLightAt(wx, wy + 1, wz) > 0 || getBlockLightAt(wx, wy - 1, wz) > 0 ||
        getBlockLightAt(wx, wy, wz + 1) > 0 || getBlockLightAt(wx, wy, wz - 1) > 0
    );
    it->second.setLocalBlock(lx,wy,lz,type);
    if (!skyLightRelevant && oldOpacity != newOpacity) {
        skyLightRelevant = getSkyLightAt(wx, wy + 1, wz) > 0;
    }
    if (!blockLightRelevant && oldOpacity != newOpacity) {
        blockLightRelevant = getBlockLightAt(wx, wy + 1, wz) > 0;
    }
    // Соседние чанки больше не инвалидируются синхронно: если блок стоит на границе,
    // rebuildChunkMeshesImmediatelyAround ниже поставит нужные чанки в очередь.
    waterChunksCacheValid = false;

    const bool lightEmitterChanged = oldEmission != newEmission;
    if (lightEmitterChanged) {
        updateBlockLightIncremental(wx, wy, wz, oldEmission, newEmission);
        if (oldOpacity != newOpacity) {
            scheduleSkyLightColumnsAroundAsync(wx, wz);
        }
    }

    // Не запускаем полный rebuildSkyLightRegion из пути клика: он обходит большую область
    // по всей высоте мира и именно на обычных блоках даёт заметный фриз. Для смены
    // непрозрачности достаточно дешёвого вертикального обновления ближайших колонок.
    if (!lightEmitterChanged && skyLightRelevant) {
        scheduleSkyLightColumnsAroundAsync(wx, wz);
    }

    // Полную перестройку блочного света оставляем только когда рядом реально был
    // распространяющийся блочный свет. В обычном случае это false, поэтому постановка
    // камня/земли/досок больше не запускает тяжёлый пересчёт освещения региона.
    if (blockLightRelevant && !lightEmitterChanged) {
        onBlockChangedGlobal(wx, wy, wz, false, true);
    } else if (!lightEmitterChanged && !skyLightRelevant) {
        // No light rebuild is pending; refresh the edited chunk and border
        // neighbours through the coalescing interaction-mesh queue.
        rebuildChunkMeshesImmediatelyAround(cx, cz, lx, lz);
    }
}

void integratePendingChunkData(int maxPerFrame) {
    std::vector<std::pair<glm::ivec2, std::shared_ptr<ChunkData>>> readyChunks;
    readyChunks.reserve(maxPerFrame);

    {
        std::lock_guard<std::mutex> lock(chunkMutex);
        auto it = pendingData.begin();
        while (it != pendingData.end() && (int)readyChunks.size() < maxPerFrame) {
            readyChunks.push_back(*it);
            it = pendingData.erase(it);
        }
    }

    std::vector<glm::ivec2> integratedChunks;
    integratedChunks.reserve(readyChunks.size());

    for (auto& [chunkPos, chunkData] : readyChunks) {
        auto loadedIt = loadedChunks.find(chunkPos);
        if (loadedIt == loadedChunks.end()) continue;

        loadedIt->second.data = chunkData;
        loadedIt->second.meshReady = false;
        loadedIt->second.dirty = false;
        loadedIt->second.invalidateNeighbors();

        if (chunkDataNeedsBlockLightRebuild(chunkData)) {
            scheduleBlockLightRebuild(chunkPos);
        }
    }
}

void updateChunksAroundCamera(const glm::vec3& cameraPos, bool loadFromFile) {
    int centerCX = (int)std::floor(cameraPos.x / CHUNK_SIZE_X);
    int centerCZ = (int)std::floor(cameraPos.z / CHUNK_SIZE_Z);
    static glm::ivec2 lastRequestedCenter(std::numeric_limits<int>::min(), std::numeric_limits<int>::min());

    const int integrateBudget = fastChunkLoadingMode ? 24 : 2;
    integratePendingChunkData(integrateBudget);
    processPendingBlockLightRebuilds(fastChunkLoadingMode ? 2 : 1);
    processPendingBlockLightUpdates(fastChunkLoadingMode ? 1800 : 900);
    processPendingBlockLightRegionRebuilds(fastChunkLoadingMode ? 12000 : 6000);
    processPendingSkyLightColumnUpdates(fastChunkLoadingMode ? 24 : 2);
    processPendingInteractionMeshRebuilds(1);
    processPendingLightMeshRebuilds(fastChunkLoadingMode ? 6 : 4);

    if (!loadedChunks.empty() && lastRequestedCenter.x == centerCX && lastRequestedCenter.y == centerCZ) {
        return;
    }

    lastRequestedCenter = {centerCX, centerCZ};

    const int LOAD_RADIUS = 13;
    std::unordered_set<glm::ivec2, hash_ivec2> needed;
    for (int dx=-LOAD_RADIUS; dx<=LOAD_RADIUS; ++dx)
        for (int dz=-LOAD_RADIUS; dz<=LOAD_RADIUS; ++dz)
            needed.insert({centerCX+dx, centerCZ+dz});
    bool changed = false;
    for (auto it=loadedChunks.begin(); it!=loadedChunks.end(); ) {
        if (needed.find(it->first)==needed.end()) { it->second.saveAsync(); it=loadedChunks.erase(it); changed=true; }
        else ++it;
    }
    for (const auto& key : needed)
        if (loadedChunks.find(key)==loadedChunks.end()) {
            loadedChunks.emplace(std::piecewise_construct, std::forward_as_tuple(key.x,key.y), std::forward_as_tuple(key.x,key.y,loadFromFile));
            changed=true;
        }
        if (changed) {
            waterChunksCacheValid = false;
            alphaChunksCacheValid = false;
            lastChunkForMesh = nullptr;  // ДОБАВЬТЕ ЭТУ СТРОКУ
        }
}

void buildChunkMeshesNearCamera(int maxPerFrame) {
    struct Candidate {
        float dist2;
        Chunk* chunk;
    };

    static std::vector<Candidate> candidates;
    candidates.clear();
    candidates.reserve(loadedChunks.size());

    int built = 0;
    for (auto& [pos, chunk] : loadedChunks) {
        if (!chunk.data || chunk.meshReady) continue;

        float chunkCenterX = pos.x * CHUNK_SIZE_X + CHUNK_SIZE_X * 0.5f;
        float chunkCenterZ = pos.y * CHUNK_SIZE_Z + CHUNK_SIZE_Z * 0.5f;
        float dx = chunkCenterX - cameraPos.x;
        float dz = chunkCenterZ - cameraPos.z;
        candidates.push_back({dx * dx + dz * dz, &chunk});
    }

    if (candidates.size() > 1) {
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            return a.dist2 < b.dist2;
        });
    }

    for (const Candidate& candidate : candidates) {
        if (built >= maxPerFrame) break;
        candidate.chunk->buildMesh();
        built++;
    }
}

void rebuildChunkMeshesImmediatelyAround(int cx, int cz, int lx, int lz) {
    glm::ivec2 rebuildList[5];
    int rebuildCount = 0;

    rebuildList[rebuildCount++] = {cx, cz};
    if (lx == 0) rebuildList[rebuildCount++] = {cx - 1, cz};
    if (lx == CHUNK_SIZE_X - 1) rebuildList[rebuildCount++] = {cx + 1, cz};
    if (lz == 0) rebuildList[rebuildCount++] = {cx, cz - 1};
    if (lz == CHUNK_SIZE_Z - 1) rebuildList[rebuildCount++] = {cx, cz + 1};

    lastInteractionMeshRebuildTime = glfwGetTime();

    for (int i = 0; i < rebuildCount; ++i) {
        auto it = loadedChunks.find(rebuildList[i]);
        if (it == loadedChunks.end() || !it->second.data) continue;

        // Обычная постановка/ломание не должна попадать в световую очередь,
        // иначе следующий кадр всё равно ловит buildMesh()-спайк. Держим
        // отдельную, медленную очередь пользовательских правок.
        if (queuedInteractionMeshRebuildChunks.insert(rebuildList[i]).second) {
            pendingInteractionMeshRebuildChunks.push(rebuildList[i]);
        }
    }
}

void processPendingInteractionMeshRebuilds(int maxPerFrame) {
    if (pendingInteractionMeshRebuildChunks.empty()) return;
    // Do not bake partially updated block-light data into a chunk mesh.
    if (activeBlockLightUpdate.active || !pendingBlockLightChanges.empty() ||
        activeBlockLightRegionRebuild.active || !pendingBlockLightRegionRebuilds.empty()) return;

    const double now = glfwGetTime();
    constexpr double MIN_SECONDS_BETWEEN_INTERACTION_MESH_BUILDS = 0.045;
    if (now - lastInteractionMeshRebuildTime < MIN_SECONDS_BETWEEN_INTERACTION_MESH_BUILDS) return;

    int processed = 0;
    while (processed < maxPerFrame && !pendingInteractionMeshRebuildChunks.empty()) {
        glm::ivec2 chunkPos = pendingInteractionMeshRebuildChunks.front();
        pendingInteractionMeshRebuildChunks.pop();
        queuedInteractionMeshRebuildChunks.erase(chunkPos);

        auto it = loadedChunks.find(chunkPos);
        if (it == loadedChunks.end() || !it->second.data) continue;
        it->second.buildMesh();
        lastInteractionMeshRebuildTime = now;
        ++processed;
    }
}

void scheduleChunkMeshRebuildRegion(const LightRegion& rawRegion) {
    auto floorDiv = [](int value, int divisor) {
        return (value >= 0) ? value / divisor : (value - divisor + 1) / divisor;
    };

    int minCX = floorDiv(rawRegion.minX, CHUNK_SIZE_X);
    int maxCX = floorDiv(rawRegion.maxX, CHUNK_SIZE_X);
    int minCZ = floorDiv(rawRegion.minZ, CHUNK_SIZE_Z);
    int maxCZ = floorDiv(rawRegion.maxZ, CHUNK_SIZE_Z);

    for (int cx = minCX; cx <= maxCX; ++cx) {
        for (int cz = minCZ; cz <= maxCZ; ++cz) {
            glm::ivec2 chunkPos(cx, cz);
            if (queuedLightMeshRebuildChunks.insert(chunkPos).second) {
                pendingLightMeshRebuildChunks.push(chunkPos);
            }
        }
    }
}

void processPendingLightMeshRebuilds(int maxPerFrame) {
    // Sky-light updates can enqueue meshes while a block-light region is still
    // being recalculated. Wait so the rebuilt mesh contains the final lighting.
    if (activeBlockLightUpdate.active || !pendingBlockLightChanges.empty() ||
        activeBlockLightRegionRebuild.active || !pendingBlockLightRegionRebuilds.empty()) return;

    int processed = 0;
    while (processed < maxPerFrame && !pendingLightMeshRebuildChunks.empty()) {
        glm::ivec2 chunkPos = pendingLightMeshRebuildChunks.front();
        pendingLightMeshRebuildChunks.pop();
        queuedLightMeshRebuildChunks.erase(chunkPos);

        auto it = loadedChunks.find(chunkPos);
        if (it == loadedChunks.end() || !it->second.data) continue;
        it->second.buildMesh();
        ++processed;
    }
}

void updateWaterChunksCache() {
    if (waterChunksCacheValid) return;
    waterChunksCache.clear();
    for (auto& pair : loadedChunks) if (pair.second.vao[5]) waterChunksCache.push_back(&pair.second);
    waterChunksCacheValid = true;
}

void updateAlphaChunksCache() {
    if (alphaChunksCacheValid) return;
    alphaChunksCache.clear();
    alphaChunksCache.reserve(loadedChunks.size());
    for (auto& pair : loadedChunks) {
        if (pair.second.meshReady && (pair.second.hasCutoutAlpha || pair.second.hasBlendedAlpha)) {
            alphaChunksCache.push_back(&pair.second);
        }
    }
    lastCameraPosForAlphaSort = glm::vec3(std::numeric_limits<float>::infinity());
    alphaChunksCacheValid = true;
}
void saveAllChunks() {
    saveCurrentWorldMetadata();
    for (auto& p : loadedChunks) {
        if (p.second.dirty) p.second.saveAsync();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2000));
}

unsigned int loadTextureStrip(const char* path, bool forceAlpha) {
    unsigned int tex; glGenTextures(1,&tex); glBindTexture(GL_TEXTURE_2D,tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    int w,h,c; unsigned char* data = stbi_load(path, &w, &h, &c, forceAlpha?4:0);
    if (data) {
        GLenum fmt = (forceAlpha||c==4) ? GL_RGBA : GL_RGB;
        glTexImage2D(GL_TEXTURE_2D,0,fmt,w,h,0,fmt,GL_UNSIGNED_BYTE,data); glGenerateMipmap(GL_TEXTURE_2D);
    } else { unsigned char d[4]={255,255,255,255}; glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,d); }
    stbi_image_free(data); return tex;
}

bool loadBlockConfig(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return false;
    json data = json::parse(f);
    for (auto& item : data["blocks"]) {
        BlockType bt;
        bt.id = item["id"];
        bt.name = item["name"];
        std::string texPath = item["texture_strip"];
        bt.transparent = item.value("transparent", false);
        bool codeAlpha = codeAlphaBlocks.find(bt.id) != codeAlphaBlocks.end();
        if (codeAlpha) {
            bt.transparent = true;
        }
        bt.textureID = loadTextureStrip(texPath.c_str(), bt.id == 5 || bt.transparent);
        bt.lightEmission = item.value("light", 0);
        bt.textureParts = item.value("texture_parts", 3);  // По умолчанию 3 части
        
        blockTypes[bt.id] = bt;
        isSolidBlockFast[bt.id] = (bt.id!=0 && bt.id!=5);
        blockHasAlpha[bt.id] = (bt.id != 5 && bt.transparent);
        blockDrawsSameAlphaFaces[bt.id] = codeAlpha;
        blockLightEmission[bt.id] = bt.lightEmission;
        maxBlockLightRadius = std::max(maxBlockLightRadius, bt.lightEmission);
        blockOpacity[bt.id] = getLightOpacity(bt.id);

        if (item.contains("sounds")) {
            for (auto& [category, pattern] : item["sounds"].items()) {
                std::string patternStr = pattern;
                soundManager.loadSoundsForBlock(bt.id, "sounds/", patternStr);
            }
        }
    }
    return !blockTypes.empty();
}

bool rayCast(glm::vec3 origin, glm::vec3 dir, int& hx, int& hy, int& hz, int& face, float maxDist) {
    dir = glm::normalize(dir);
    glm::ivec3 pos((int)std::floor(origin.x+0.5f), (int)std::floor(origin.y+0.5f), (int)std::floor(origin.z+0.5f));
    glm::ivec3 step; step.x = (dir.x>0)?1:(dir.x<0)?-1:0; step.y = (dir.y>0)?1:(dir.y<0)?-1:0; step.z = (dir.z>0)?1:(dir.z<0)?-1:0;
    float tDeltaX = (dir.x!=0)?fabs(1.0f/dir.x):INFINITY, tDeltaY = (dir.y!=0)?fabs(1.0f/dir.y):INFINITY, tDeltaZ = (dir.z!=0)?fabs(1.0f/dir.z):INFINITY;
    float tMaxX, tMaxY, tMaxZ;
    if (dir.x>0) tMaxX = ((pos.x+0.5f)-origin.x)/dir.x; else if (dir.x<0) tMaxX = ((pos.x-0.5f)-origin.x)/dir.x; else tMaxX=INFINITY;
    if (dir.y>0) tMaxY = ((pos.y+0.5f)-origin.y)/dir.y; else if (dir.y<0) tMaxY = ((pos.y-0.5f)-origin.y)/dir.y; else tMaxY=INFINITY;
    if (dir.z>0) tMaxZ = ((pos.z+0.5f)-origin.z)/dir.z; else if (dir.z<0) tMaxZ = ((pos.z-0.5f)-origin.z)/dir.z; else tMaxZ=INFINITY;
    for (int i=0; i<200; ++i) {
        int block = getBlockAt(pos.x,pos.y,pos.z);
        if (block!=0 && block!=5) { hx=pos.x; hy=pos.y; hz=pos.z; return true; }
        if (tMaxX <= tMaxY && tMaxX <= tMaxZ) { if (tMaxX>maxDist) break; pos.x+=step.x; face=(dir.x>0)?1:0; tMaxX+=tDeltaX; }
        else if (tMaxY <= tMaxX && tMaxY <= tMaxZ) { if (tMaxY>maxDist) break; pos.y+=step.y; face=(dir.y>0)?3:2; tMaxY+=tDeltaY; }
        else { if (tMaxZ>maxDist) break; pos.z+=step.z; face=(dir.z>0)?5:4; tMaxZ+=tDeltaZ; }
    }
    return false;
}

// Функция расчета урона от падения (по формуле Minecraft)
float calculateFallDamage(float distance) {
    // В Minecraft: урон = расстояние_падения - 3
    // Каждые 1 сердце = 2 HP
    float damage = distance - MIN_FALL_DAMAGE_HEIGHT;
    return glm::clamp(damage, 0.0f, MAX_FALL_DAMAGE_HEIGHT - MIN_FALL_DAMAGE_HEIGHT);
}

bool isWaterBlockAt(float x, float y, float z) {
    int bx = static_cast<int>(std::floor(x));
    int by = static_cast<int>(std::floor(y));
    int bz = static_cast<int>(std::floor(z));
    return getBlockAt(bx, by, bz) == 5;
}

bool isCameraUnderwater() {
    return isWaterBlockAt(renderCameraPos.x, renderCameraPos.y, renderCameraPos.z);
}

void renderUnderwaterOverlay(int screenW, int screenH, float currentTime) {
    if (!underwaterOverlayTexture) return;

    const float tile = 128.0f;
    const float uOffset = std::fmod(currentTime * 0.03f + yaw * 0.0025f, 1.0f);
    const float vOffset = std::fmod(currentTime * 0.02f - pitch * 0.0035f, 1.0f);
    const float uScale = static_cast<float>(screenW) / tile;
    const float vScale = static_cast<float>(screenH) / tile;

    drawRectangleUV(0.0f, 0.0f, static_cast<float>(screenW), static_cast<float>(screenH),
        underwaterOverlayTexture, screenW, screenH,
        uOffset, vOffset, uOffset + uScale, vOffset + vScale);
}

bool isPlayerInWater() {
    glm::vec3 feetPos = cameraPos - glm::vec3(0.0f, EYE_HEIGHT, 0.0f);
    
    // Проверяем несколько точек для более точного определения
    glm::vec3 checkPoints[] = {
        feetPos,                                    // Ноги
        feetPos + glm::vec3(0.0f, 0.5f, 0.0f),     // Колени
        feetPos + glm::vec3(0.0f, 1.0f, 0.0f),     // Пояс
        cameraPos                                   // Голова
    };
    
    for (const auto& point : checkPoints) {
        int blockX = static_cast<int>(std::floor(point.x));
        int blockY = static_cast<int>(std::floor(point.y));
        int blockZ = static_cast<int>(std::floor(point.z));
        
        if (getBlockAt(blockX, blockY, blockZ) == 5) {
            return true;
        }
    }
    return false;
}

// Функция нанесения урона
void applyDamage(int damage) {
    if (damage <= 0 || invulnerabilityTimer > 0.0f) return;
    
    playerHealth -= damage;
    invulnerabilityTimer = INVULNERABILITY_DURATION;
    soundManager.playPlayerSound("hurt", true);
    // Эффект отбрасывания (красный экран) можно добавить позже
    std::cout << "Player took " << damage << " damage! Health: " << playerHealth << std::endl;
    
    // Проверка смерти
    if (playerHealth <= 0) {
        playerHealth = 0;
        // Здесь можно добавить логику смерти (респавн и т.д.)
        std::cout << "Player died!" << std::endl;
        
        // Временный респавн: восстанавливаем здоровье и телепортируем на спавн
        playerHealth = MAX_PLAYER_HEALTH;
        cameraPos = glm::vec3(0.0f, 200.0f, 0.0f);
        playerVelocity = glm::vec3(0.0f);
        fallDistance = 0.0f;
        placePlayerOnGround();
    }
}

void scanAmbientSounds() {
    std::string ambientDir = "sounds/ambient_sounds";
    if (!fs::exists(ambientDir)) {
        fs::create_directories(ambientDir);
        std::cout << "Created ambient sounds directory: " << ambientDir << std::endl;
        return;
    }
    
    for (const auto& entry : fs::directory_iterator(ambientDir)) {
        if (entry.is_regular_file()) {
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".wav" || ext == ".ogg" || ext == ".flac") { // SFML не поддерживает MP3 через SoundBuffer
                sf::SoundBuffer buffer;
                if (buffer.loadFromFile(entry.path().string())) {
                    ambientSoundBuffers.push_back(std::move(buffer));
                    std::cout << "Loaded ambient sound: " << entry.path().filename() << std::endl;
                } else {
                    std::cerr << "Failed to load ambient sound: " << entry.path() << std::endl;
                }
            }
        }
    }
    
    std::cout << "Total ambient sounds loaded: " << ambientSoundBuffers.size() << std::endl;
}

// ----------------------------------------------------------------------
// Состояния игры
// ----------------------------------------------------------------------
enum class GameState {
    MAIN_MENU,
    WORLD_SELECT_MENU,
    LOADING_GAME,
    LANGUAGE_MENU,
    IN_GAME,
    MAIN_MENU_OPTIONS,
    PAUSE_MENU,
    CREATIVE_INVENTORY,
    DELETE_WORLD_CONFIRM_MENU
};


GameState currentState = GameState::MAIN_MENU;
bool gameStarted = false;          // для совместимости со звуком и некоторыми проверками
bool isLoadingGame = false;
bool movementEnabled = false;
bool playerPlaced = false;
float loadingTimer = 0.0f;
bool gamePaused = false;           // дублирует состояние, но оставлено для удобства

double mouseX=0, mouseY=0;
int currentScreenW=SCR_WIDTH, currentScreenH=SCR_HEIGHT;
float stepSoundTimer = 0.0f;
const float STEP_SOUND_INTERVAL = 0.4f;
const float STEP_GROUND_GRACE_TIME = 0.12f;

// Forward declarations функций состояний
void updateMainMenu(GLFWwindow* window);
void renderMainMenu(int screenW, int screenH);
void handleMainMenuClick(GLFWwindow* window, int button);
void renderLanguageMenu(int screenW, int screenH);
void handleLanguageMenuClick(GLFWwindow* window, int button);
void updateWorldSelectMenu(GLFWwindow* window);
void renderWorldSelectMenu(int screenW, int screenH);
void handleWorldSelectMenuClick(GLFWwindow* window, int button);

void startNewGame();
void loadGame();
void exitToMenu(GLFWwindow* window, int& sw, int& sh);

void updateGame(GLFWwindow* window, float deltaTime);
void renderGame(int screenW, int screenH, float currentTime);
void processInputInGame(GLFWwindow* window, float deltaTime);

void updatePauseMenu(GLFWwindow* window);
void renderPauseMenu(int screenW, int screenH);
void handlePauseMenuClick(GLFWwindow* window, int button);
void scroll_callback(GLFWwindow* window, double xoffset, double yoffset);
bool areChunksReady();





void renderSingleBlockModel(int blockType) {
    static std::unordered_map<int, unsigned int> singleBlockVAO;
    static std::unordered_map<int, unsigned int> singleBlockVBO;
    static std::unordered_map<int, size_t> singleBlockVertexCount;
    
    if (singleBlockVAO.find(blockType) == singleBlockVAO.end()) {
        std::vector<float> vertices;
        
        // Получаем количество частей текстуры
        int textureParts = 3;
        auto btIt = blockTypes.find(blockType);
        if (btIt != blockTypes.end()) {
            textureParts = btIt->second.textureParts;
        }
        
        float size = 1.0f;
        
        // Функция добавления грани с правильными UV
        auto addFace = [&](const float* faceVerts, int faceIdx) {
            glm::vec3 normal;
            switch(faceIdx) {
                case 0: normal = glm::vec3(-1,0,0); break;
                case 1: normal = glm::vec3(1,0,0); break;
                case 2: normal = glm::vec3(0,-1,0); break;
                case 3: normal = glm::vec3(0,1,0); break;
                case 4: normal = glm::vec3(0,0,1); break;
                case 5: normal = glm::vec3(0,0,-1); break;
            }
            
            float uScale = 1.0f / textureParts;
            float uOff;
            
            if (textureParts == 3) {
                if (faceIdx == 3) uOff = 0.0f;           // Верх
                else if (faceIdx == 2) uOff = 2.0f * uScale; // Низ
                else uOff = uScale;                        // Бок
            }
            else if (textureParts == 4) {
                if (faceIdx == 3) uOff = 0.0f;           // Верх
                else if (faceIdx == 2) uOff = 3.0f * uScale; // Низ
                else if (faceIdx == 0 || faceIdx == 1)    // Лево/право
                    uOff = 1.0f * uScale;                  // Бок1
                else                                        // Перед/зад
                    uOff = 2.0f * uScale;                  // Бок2
            }
            else if (textureParts == 6) {
                switch(faceIdx) {
                    case 3: uOff = 0.0f; break;            // Верх
                    case 4: uOff = 1.0f * uScale; break;   // Перед
                    case 1: uOff = 2.0f * uScale; break;   // Право
                    case 5: uOff = 3.0f * uScale; break;   // Зад
                    case 0: uOff = 4.0f * uScale; break;   // Лево
                    case 2: uOff = 5.0f * uScale; break;   // Низ
                }
            }
            
            float uvs[] = { 0,1, 1,1, 1,0, 0,0 };
            int indices[] = {0,1,2, 0,2,3};
            bool foliageTint = false;
            const bool tintFace = isBiomeTintedGuiBlockFace(blockType, faceIdx, foliageTint);
            const glm::vec3 faceTintMask = tintFace ? glm::vec3(1.0f) : glm::vec3(0.0f);
            
            for (int idx : indices) {
                vertices.push_back(faceVerts[idx*3]);
                vertices.push_back(faceVerts[idx*3+1]);
                vertices.push_back(faceVerts[idx*3+2]);
                
                float u = uvs[idx*2];
                float v = uvs[idx*2+1];
                
                if (textureParts == 3 && faceIdx != 2 && faceIdx != 3) {
                    v = 1.0f - v;
                }
                
                vertices.push_back(uOff + u * uScale);
                vertices.push_back(v);
                
                vertices.push_back(normal.x);
                vertices.push_back(normal.y);
                vertices.push_back(normal.z);
                
                vertices.push_back(1.0f); // Яркость
                vertices.push_back(0.0f); // Блочный свет
                vertices.push_back(faceTintMask.r);
                vertices.push_back(faceTintMask.g);
                vertices.push_back(faceTintMask.b);
            }
        };
        
        // LEFT FACE
        float leftFace[] = {
            -size/2, -size/2, -size/2,
            -size/2, -size/2,  size/2,
            -size/2,  size/2,  size/2,
            -size/2,  size/2, -size/2
        };
        addFace(leftFace, 0);
        
        // RIGHT FACE
        float rightFace[] = {
             size/2, -size/2,  size/2,
             size/2, -size/2, -size/2,
             size/2,  size/2, -size/2,
             size/2,  size/2,  size/2
        };
        addFace(rightFace, 1);
        
        // BOTTOM FACE
        float bottomFace[] = {
            -size/2, -size/2, -size/2,
             size/2, -size/2, -size/2,
             size/2, -size/2,  size/2,
            -size/2, -size/2,  size/2
        };
        addFace(bottomFace, 2);
        
        // TOP FACE
        float topFace[] = {
            -size/2,  size/2,  size/2,
             size/2,  size/2,  size/2,
             size/2,  size/2, -size/2,
            -size/2,  size/2, -size/2
        };
        addFace(topFace, 3);
        
        // FRONT FACE
        float frontFace[] = {
            -size/2, -size/2,  size/2,
             size/2, -size/2,  size/2,
             size/2,  size/2,  size/2,
            -size/2,  size/2,  size/2
        };
        addFace(frontFace, 4);
        
        // BACK FACE
        float backFace[] = {
             size/2, -size/2, -size/2,
            -size/2, -size/2, -size/2,
            -size/2,  size/2, -size/2,
             size/2,  size/2, -size/2
        };
        addFace(backFace, 5);
        
        unsigned int vao, vbo;
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);
        
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, WORLD_VERTEX_FLOATS*sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, WORLD_VERTEX_FLOATS*sizeof(float), (void*)(3*sizeof(float)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, WORLD_VERTEX_FLOATS*sizeof(float), (void*)(5*sizeof(float)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, WORLD_VERTEX_FLOATS*sizeof(float), (void*)(8*sizeof(float)));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, WORLD_VERTEX_FLOATS*sizeof(float), (void*)(9*sizeof(float)));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, WORLD_VERTEX_FLOATS*sizeof(float), (void*)(10*sizeof(float)));
        glEnableVertexAttribArray(5);
        
        singleBlockVAO[blockType] = vao;
        singleBlockVBO[blockType] = vbo;
        singleBlockVertexCount[blockType] = vertices.size() / WORLD_VERTEX_FLOATS;
    }
    
    auto it = blockTypes.find(blockType);
    if (it != blockTypes.end()) {
        const bool usesGuiBiomeTint = (blockType == BLOCK_GRASS || blockType == BLOCK_OAK_LEAVES);
        if (usesGuiBiomeTint) {
            const glm::vec3 guiTint = getGuiBiomeTintColor(blockType == BLOCK_OAK_LEAVES);
            glUniform3fv(u_guiBiomeTint_location, 1, glm::value_ptr(guiTint));
        }
        glUniform1i(u_useBiomeTint_location, usesGuiBiomeTint ? 2 : 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, it->second.textureID);
        glBindVertexArray(singleBlockVAO[blockType]);
        glDrawArrays(GL_TRIANGLES, 0, singleBlockVertexCount[blockType]);
        glUniform1i(u_useBiomeTint_location, 0);
    }
}

void renderItemIconFlat(int itemId, int screenX, int screenY, int size, int screenW, int screenH) {
    auto it = itemTypes.find(itemId);
    if (it == itemTypes.end() || it->second.textureID == 0) return;
    drawRectangle(screenX, screenY, static_cast<float>(size), static_cast<float>(size), it->second.textureID, screenW, screenH);
}

void addFaceToVerticesUV(std::vector<float>& verts, 
    glm::vec3 v1, glm::vec3 v2, glm::vec3 v3, glm::vec3 v4,
    glm::vec3 normal, float uOffset, float uScale) {
    
    float uvs[] = {
        0.0f, 1.0f,  // v1
        1.0f, 1.0f,  // v2
        1.0f, 0.0f,  // v3
        0.0f, 0.0f   // v4
    };

    glm::vec3 vertices[] = {v1, v2, v3, v4};
    int indices[] = {0, 1, 2, 0, 2, 3};

    for (int idx : indices) {
        glm::vec3 vert = vertices[idx];
        verts.push_back(vert.x);
        verts.push_back(vert.y);
        verts.push_back(vert.z);

        float u = uvs[idx * 2];
        float v = uvs[idx * 2 + 1];
        // Применяем смещение и масштаб для выбора нужной текстуры
        verts.push_back(uOffset + u * uScale);
        verts.push_back(v);

        verts.push_back(normal.x);
        verts.push_back(normal.y);
        verts.push_back(normal.z);

        verts.push_back(1.0f); // Яркость
        verts.push_back(0.0f); // Блочный свет для GUI-модели
    }
}

void render3DItemInGUI(int blockType, float screenX, float screenY, 
    float width, float height, float currentTime) {
if (blockType == 0 || blockTypes.find(blockType) == blockTypes.end()) 
return;

// Сохраняем текущие настройки OpenGL
GLboolean depthTest = glIsEnabled(GL_DEPTH_TEST);
GLboolean cullFace = glIsEnabled(GL_CULL_FACE);
GLboolean blend = glIsEnabled(GL_BLEND);
GLint viewport[4];
glGetIntegerv(GL_VIEWPORT, viewport);

// Временно меняем параметры для рендеринга в GUI
glEnable(GL_DEPTH_TEST);
glEnable(GL_CULL_FACE);
glDisable(GL_BLEND);

// Устанавливаем viewport на область предмета
glViewport((GLint)screenX, (GLint)screenY, (GLsizei)width, (GLsizei)height);

// Создаём проекцию для предмета (перспективная, но с фиксированным углом)
glm::mat4 proj = glm::perspective(glm::radians(45.0f), width / height, 0.1f, 10.0f);

// Камера: смотрим на предмет с определённого угла
glm::vec3 itemPos = glm::vec3(0.0f, 0.0f, 0.0f);
glm::vec3 cameraPosItem = glm::vec3(1.5f, 1.2f, 2.0f);  // Сбоку-сверху
glm::vec3 cameraTarget = itemPos;
glm::mat4 view = glm::lookAt(cameraPosItem, cameraTarget, glm::vec3(0.0f, 1.0f, 0.0f));

// Анимация вращения (медленно крутится)
float rotationAngle = currentTime * 30.0f;  // 30 градусов в секунду
glm::mat4 model = glm::rotate(glm::mat4(1.0f), glm::radians(rotationAngle), glm::vec3(0.0f, 1.0f, 0.0f));
model = glm::scale(model, glm::vec3(0.8f));  // Немного уменьшаем

glUseProgram(shaderProgram);
glUniformMatrix4fv(u_modelLoc, 1, GL_FALSE, glm::value_ptr(model));
glUniformMatrix4fv(u_viewLoc, 1, GL_FALSE, glm::value_ptr(view));
glUniformMatrix4fv(u_projLoc, 1, GL_FALSE, glm::value_ptr(proj));

// Временно отключаем динамическое освещение для GUI
glUniform1f(u_sunIntensity_location, 0.8f);
glUniform1f(u_ambientBase_location, 0.5f);
glUniform1i(u_isWater_location, 0);

// Рендерим блок как отдельную модель
// Для простоты используем тот же подход, что и для чанков, но для одного блока
renderSingleBlockModel(blockType);

// Восстанавливаем настройки
glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);

if (depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
if (cullFace) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
}



// ----------------------------------------------------------------------
// Реализация функций состояний
// ----------------------------------------------------------------------

void startNewGame() {
    refreshWorldMenuEntries();
    currentWorldFolderName = makeUniqueWorldFolderName();
    currentWorldDisplayName = makeDefaultWorldDisplayName();
    currentWorldSeed = generateWorldSeed();
    selectedWorldFolderName = currentWorldFolderName;

    gameStarted = true;
    movementEnabled = false;
    playerPlaced = false;
    loadingTimer = 0.0f;
    isLoadingGame = false;
    fastChunkLoadingMode = true;

    resetPlayerStateForNewWorld();
    fs::create_directories(getCurrentChunksPath());
    saveCurrentWorldMetadata();
    initWorldNoise();
    workerThread = std::thread(workerFunction);
    updateChunksAroundCamera(cameraPos, false);
    initReticle();
    startMusic();
    glfwSetInputMode(glfwGetCurrentContext(), GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    currentState = GameState::LOADING_GAME;
}

void loadGame() {
    if (worldListState.selectedIndex < 0 || worldListState.selectedIndex >= static_cast<int>(availableWorlds.size())) {
        return;
    }

    const WorldSummary& selectedWorld = availableWorlds[worldListState.selectedIndex];
    if (!loadWorldMetadata(selectedWorld.folderName, true)) {
        return;
    }

    selectedWorldFolderName = selectedWorld.folderName;
    gameStarted = true;
    movementEnabled = false;
    playerPlaced = false;
    loadingTimer = 0.0f;
    isLoadingGame = true;
    fastChunkLoadingMode = true;
    initWorldNoise();
    workerThread = std::thread(workerFunction);
    updateChunksAroundCamera(cameraPos, true);
    initReticle();
    startMusic();
    glfwSetInputMode(glfwGetCurrentContext(), GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    currentState = GameState::LOADING_GAME;
}

void exitToMenu(GLFWwindow* window, int& sw, int& sh) {
    if (gameStarted) {
        saveAllChunks();
    }

    if (ambientSound) {
        delete ambientSound;
        ambientSound = nullptr;
    }
    ambientSoundPlaying = false;
    ambientSoundBuffers.clear();
    gameStarted = false;
    movementEnabled = false;
    playerPlaced = false;
    loadingTimer = 0.0f;
    gamePaused = false;
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    loadedChunks.clear();
    waterChunksCache.clear();
    waterChunksCacheValid = false;
    pendingLightMeshRebuildChunks = std::queue<glm::ivec2>();
    queuedLightMeshRebuildChunks.clear();
    pendingInteractionMeshRebuildChunks = std::queue<glm::ivec2>();
    queuedInteractionMeshRebuildChunks.clear();
    lastInteractionMeshRebuildTime = 0.0;
    pendingSkyLightColumnUpdates = std::queue<glm::ivec2>();
    queuedSkyLightColumnUpdates.clear();
    {
        std::lock_guard<std::mutex> lock(chunkMutex);
        pendingData.clear();
        pendingLoad.clear();
        pendingGen.clear();
    }
    lastChunkForMesh = nullptr;
    lastChunkCoordsForMesh = glm::ivec2(0,0);
    fastChunkLoadingMode = false;
    workerRunning = false;
    if (workerThread.joinable()) workerThread.join();
    workerRunning = true;
    glfwGetWindowSize(window, &sw, &sh);
    updateButtonPositions(sw, sh);
    updatePhotoPosition(sw, sh);
    stopMusic();
    playerVelocity = glm::vec3(0.0f);
    isOnGround = false;
    cameraPos = glm::vec3(0.0f, 200.0f, 0.0f);
    yaw = -90.0f;
    pitch = 0.0f;
    cameraFront = glm::vec3(0,0,-1);
    firstMouse = true;
    selectedWorldFolderName.clear();
    currentState = GameState::MAIN_MENU;
    lastChunkForMesh = nullptr;
    lastChunkCoordsForMesh = glm::ivec2(0,0);
    refreshWorldMenuEntries();
}

bool areChunksReady() {
    int ccx = (int)std::floor(cameraPos.x/CHUNK_SIZE_X);
    int ccz = (int)std::floor(cameraPos.z/CHUNK_SIZE_Z);
    for (int dx=-5; dx<=5; ++dx)
        for (int dz=-5; dz<=5; ++dz) {
            auto it = loadedChunks.find({ccx+dx, ccz+dz});
            if (it == loadedChunks.end() || !it->second.data || !it->second.meshReady)
                return false;
        }
    return true;
}

bool loadItemConfig(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return false;

    json data = json::parse(f);
    itemTypes.clear();

    for (auto& item : data["items"]) {
        ItemType it;
        it.id = item["id"];
        it.name = item.value("name", "");
        it.displayName = item.value("displayName", it.name);
        it.maxStack = item.value("maxStack", 64);

        const std::string textureField = item.value("texture", "None");
        it.isBlock = (textureField == "None");

        if (!it.isBlock) {
            std::string texturePath = textureField;
            if (texturePath.rfind("textures/", 0) != 0) {
                texturePath = "textures/items/" + texturePath;
            }
            it.textureID = loadUITexture(texturePath.c_str());
        }

        itemTypes[it.id] = std::move(it);
    }
    return true;
}

void updateMainMenu(GLFWwindow* window) {
    // Ничего не делаем в главном меню (все через коллбэки)
}

void renderMainMenu(int screenW, int screenH) {
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    if (menuBackgroundLightTexture || menuBackgroundTexture)
        drawTiledBackground(menuBackgroundLightTexture != 0 ? menuBackgroundLightTexture : menuBackgroundTexture, screenW, screenH);
    if (menuPhotoTexture)
        drawRectangle(photoAbsX, photoAbsY, photoAbsW, photoAbsH, menuPhotoTexture, screenW, screenH);
    
    for (int i = 0; i < MAIN_MENU_BUTTON_COUNT; ++i) {
        unsigned int tex = menuButtonTexture;
        const bool hovered = isMouseOverButton(buttons[i], mouseX, mouseY);
        if (menuButtonHighlightTexture && hovered) {
            tex = menuButtonHighlightTexture;
        }
        drawRectangle(buttons[i].absX, buttons[i].absY, buttons[i].absW, buttons[i].absH, tex, screenW, screenH);

        // Не рисуем текст для кнопки с текстурой (индекс 5)
        if (i != 5) {
            const float textScale = fitMinecraftButtonTextScale(buttons[i].label, buttons[i].absW, buttons[i].absH);
            drawMinecraftTextCentered(
                buttons[i].label,
                buttons[i].absX + buttons[i].absW * 0.5f,
                buttons[i].absY + buttons[i].absH * 0.52f,
                textScale,
                screenW,
                screenH,
                getMenuTextColor(hovered)
            );
        }
    }
    
    // Кнопка языка с текстурой
    if (languageButtonTexture) {
        const bool langHovered = isMouseOverButton(buttons[5], mouseX, mouseY);
        
        // Рисуем текстуру кнопки (используем highlight текстуру при наведении)
        unsigned int texToDraw = languageButtonTexture;
        if (langHovered && menuButtonHighlightTexture) {
            // Рисуем рамку подсветки СВЕРХУ, а не вместо
            drawRectangle(buttons[5].absX, buttons[5].absY, buttons[5].absW, buttons[5].absH, 
                         menuButtonHighlightTexture, screenW, screenH);
        }
        // Рисуем саму иконку поверх
        drawRectangle(buttons[5].absX, buttons[5].absY, buttons[5].absW, buttons[5].absH, 
                     texToDraw, screenW, screenH);
    }
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

void updateWorldSelectMenu(GLFWwindow* window) {
    // Экран статичный, логика через клики
}

void updateMood(float deltaTime) {
    static float moodTimer = 0.0f;
    moodTimer += deltaTime;
    
    // Проверяем каждые 15 секунд
    if (moodTimer >= 15.0f) {
        moodTimer = 0.0f;
        
        // Получаем позицию игрока
        int playerX = static_cast<int>(floor(cameraPos.x));
        int playerY = static_cast<int>(floor(cameraPos.y));
        int playerZ = static_cast<int>(floor(cameraPos.z));
        
        // 1. Проверяем освещенность на уровне головы игрока
        uint8_t blockLight = getBlockLightAt(playerX, playerY, playerZ);
        uint8_t skyLight = getSkyLightAt(playerX, playerY, playerZ);
        int totalLight = std::max(blockLight, skyLight);
        
        // 2. Проверяем, есть ли блок НАД игроком (пещера/подземелье)
        bool blockAbove = false;
        // Проверяем блоки над головой (на 1-3 блока выше)
        for (int offset = 1; offset <= 4; ++offset) {
            int blockAboveId = getBlockAt(playerX, playerY + offset, playerZ);
            if (blockAboveId != 0 && blockAboveId != 5) { // Не воздух и не вода
                blockAbove = true;
                break;
            }
        }
        
        // 3. Проверяем глубину (насколько глубоко под землёй)
        // Ищем высоту поверхности (первый непрозрачный блок СВЕРХУ ВНИЗ)
        int surfaceY = CHUNK_SIZE_Y - 1;
        for (int y = CHUNK_SIZE_Y - 1; y >= 0; --y) {
            int blockId = getBlockAt(playerX, y, playerZ);
            if (blockId != 0 && blockId != 5) { // Нашли землю/камень
                surfaceY = y;
                break;
            }
        }
        
        // Глубина: насколько игрок ниже поверхности
        // Если игрок НАД поверхностью, глубина будет отрицательной
        int depth = surfaceY - playerY;
        
        // Для отладки - раскомментируйте, чтобы видеть значения:
        std::cout << "Mood check - Light: " << totalLight 
                  << ", Block above: " << (blockAbove ? "YES" : "NO")
                  << ", SurfaceY: " << surfaceY 
                  << ", PlayerY: " << playerY
                  << ", Depth: " << depth << std::endl;
        
        // === ИСПРАВЛЕННЫЕ УСЛОВИЯ ===
        // Настроение повышается КОГДА:
        // 1. Игрок ПОД землёй (depth > 0) - в пещере
        // 2. Освещённость НИЗКАЯ (<= 7) - темно
        // 3. Есть блок НАД головой - небо не видно
        
        bool inCave = (depth > 5);           // Глубоко под землёй (минимум 5 блоков)
        bool isDark = (totalLight <= 7);      // Темно
        bool isUnderground = blockAbove;      // Есть блок над головой
        
        // Все три условия должны выполняться для ПОВЫШЕНИЯ настроения (страх/напряжение в пещере)
        bool conditionsMet = inCave && isDark && isUnderground;
        
        if (conditionsMet) {
            float oldMood = currentMood;
            currentMood += 10.0f;
            if (currentMood > 100.0f) currentMood = 100.0f;
            
            std::cout << "Mood increased (in cave!): " << oldMood << "% -> " << currentMood << "%" << std::endl;
            
            // Если настроение достигло 100%, проигрываем звук и сбрасываем
            if (currentMood >= 100.0f) {
                playRandomAmbientSound();
                currentMood = 0.0f;
                std::cout << "Mood reached 100%! Playing ambient sound." << std::endl;
            }
        } else {
            // НАОБОРОТ: на поверхности настроение медленно снижается
            if (currentMood > 0.0f) {
                float oldMood = currentMood;
                // На поверхности снижаем быстрее (10% вместо 5%)
                float decreaseAmount = 10.0f;
                currentMood -= decreaseAmount;
                if (currentMood < 0.0f) currentMood = 0.0f;
                if (oldMood != currentMood) {
                    std::cout << "Mood decreased (on surface): " << oldMood << "% -> " << currentMood << "%" << std::endl;
                }
            }
        }
    }
    
    // Обновляем состояние звука (если звук закончился)
    if (ambientSoundPlaying && ambientSound && ambientSound->getStatus() == sf::Sound::Status::Stopped) {
        ambientSoundPlaying = false;
        std::cout << "Ambient sound finished playing" << std::endl;
    }
}

void playRandomAmbientSound() {
    if (ambientSoundBuffers.empty()) {
        std::cout << "No ambient sounds available!" << std::endl;
        return;
    }
    
    static std::random_device rd;
    static std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, static_cast<int>(ambientSoundBuffers.size()) - 1);
    int index = dis(gen);
    
    // Удаляем старый звук, если он существует
    if (ambientSound) {
        delete ambientSound;
        ambientSound = nullptr;
    }
    
    // Создаём новый звук с буфером
    ambientSound = new sf::Sound(ambientSoundBuffers[index]);
    ambientSound->setVolume(70.0f); // Громкость ambient звуков (0-100)
    ambientSound->play();
    ambientSoundPlaying = true;
    
    std::cout << "Playing ambient sound " << index << " (Mood reached 100%)" << std::endl;
}

void renderMainMenuOptions(int screenW, int screenH) {
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Тот же фон, что и в главном меню
    if (menuBackgroundLightTexture || menuBackgroundTexture)
        drawTiledBackground(menuBackgroundLightTexture != 0 ? menuBackgroundLightTexture : menuBackgroundTexture, screenW, screenH);
    drawMinecraftTextCentered("Options", screenW * 0.5f, screenH * 0.08f, 3.12f, screenW, screenH, glm::vec4(1.0f));
    for (const auto& slider : optionsSliders) {
        drawSlider(slider, screenW, screenH);
    }

    auto drawOptButton = [&](const Button& btn) {
        const bool hovered = isMouseOverButton(btn, mouseX, mouseY);
        unsigned int tex = (menuButtonHighlightTexture && hovered) ? menuButtonHighlightTexture : menuButtonTexture;
        drawRectangle(btn.absX, btn.absY, btn.absW, btn.absH, tex, screenW, screenH);
        drawMinecraftTextCentered(btn.label, btn.absX + btn.absW * 0.5f, btn.absY + btn.absH * 0.52f,
            fitMinecraftButtonTextScale(btn.label, btn.absW, btn.absH), screenW, screenH, getMenuTextColor(hovered));
    };
    drawOptButton(optionsDifficultyButton);
    for (int i = 0; i < OPTIONS_ROW1_BUTTON_COUNT; ++i) drawOptButton(optionsRow1Buttons[i]);
    for (int i = 0; i < OPTIONS_ROW2_BUTTON_COUNT; ++i) drawOptButton(optionsRow2Buttons[i]);
    drawOptButton(optionsDoneButton);

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

void renderDeleteWorldConfirmMenu(int screenW, int screenH);
void handleDeleteWorldConfirmMenuClick(GLFWwindow* window, int button);

void renderWorldSelectMenu(int screenW, int screenH) {
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    const unsigned int darkTexture = menuBackgroundDarkTexture != 0 ? menuBackgroundDarkTexture : menuBackgroundTexture;
    const unsigned int lightTexture = menuBackgroundLightTexture != 0 ? menuBackgroundLightTexture : menuBackgroundTexture;

    const float topStripHeight = 120.0f;
    const float bottomStripHeight = 192.0f;
    const float listTop = topStripHeight;
    const float listBottom = screenH - bottomStripHeight;
    const float listHeight = std::max(64.0f, listBottom - listTop);
    worldListState.x = screenW * 0.275f;
    worldListState.y = listTop + 12.0f;
    worldListState.w = screenW * 0.45f;
    worldListState.h = listHeight - 8.0f;
    worldListState.rowHeight = 138.0f;
    {
        const float contentHeight = worldMenuEntries.size() * worldListState.rowHeight;
        const float verticalOffset = contentHeight < worldListState.h ? (worldListState.h - contentHeight) * 0.5f : 0.0f;
        worldListState.hoveredIndex = isInsideRect(static_cast<float>(mouseX), static_cast<float>(mouseY), worldListState.x, worldListState.y, worldListState.w, worldListState.h)
            ? static_cast<int>((static_cast<float>(mouseY) - worldListState.y - verticalOffset + worldListState.scroll) / worldListState.rowHeight)
            : -1;
    }
    if (worldListState.hoveredIndex < 0 || worldListState.hoveredIndex >= static_cast<int>(worldMenuEntries.size())) worldListState.hoveredIndex = -1;

    // 1. СНАЧАЛА рисуем тёмный фон (весь экран)
    if (darkTexture) {
        drawTiledBackground(darkTexture, screenW, screenH);
    }
    
    // 2. ПОТОМ рисуем список миров (поверх тёмного фона)
    
    renderMenuList(worldListState, worldMenuEntries, screenW, screenH);

    // 3. ЗАТЕМ рисуем светлые полосы сверху и снизу (поверх списка)
    if (lightTexture) {
        drawTiledBackground(lightTexture, screenW, screenH, 0.0f, 0.0f, static_cast<float>(screenW), topStripHeight);
        drawTiledBackground(lightTexture, screenW, screenH, 0.0f, screenH - bottomStripHeight, static_cast<float>(screenW), bottomStripHeight);
    }
    drawMinecraftTextCentered(tr("Select World", "Выбор мира", "ワールド選択"), screenW * 0.5f, 60.0f, 3.0f, screenW, screenH, glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
    // 4. НАКОНЕЦ рисуем кнопки (поверх светлых полос)
    for (int i = 0; i < WORLD_SELECT_BUTTON_COUNT; ++i) {
        bool enabled = isWorldButtonEnabled(i);
        unsigned int tex = menuButtonTexture;
        const bool hovered = isMouseOverButton(worldButtons[i], mouseX, mouseY);
        
        // Логика выбора текстуры
        if (!enabled) {
            tex = menuButtonDisabledTexture != 0 ? menuButtonDisabledTexture : menuButtonTexture;
        } else if (menuButtonHighlightTexture && hovered) {
            tex = menuButtonHighlightTexture;
        }
        
        drawRectangle(worldButtons[i].absX, worldButtons[i].absY, worldButtons[i].absW, worldButtons[i].absH, tex, screenW, screenH);
        
        // Цвет текста
        glm::vec4 textColor;
        if (!enabled) {
            textColor = glm::vec4(0.5f, 0.5f, 0.5f, 1.0f);
        } else {
            textColor = getMenuTextColor(hovered);
        }
        
        drawMinecraftTextCentered(
            worldButtons[i].label,
            worldButtons[i].absX + worldButtons[i].absW * 0.5f,
            worldButtons[i].absY + worldButtons[i].absH * 0.52f,
            fitMinecraftButtonTextScale(worldButtons[i].label, worldButtons[i].absW, worldButtons[i].absH),
            screenW,
            screenH,
            textColor
        );
    }

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

void renderDeleteWorldConfirmMenu(int screenW, int screenH) {
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    const unsigned int backgroundTexture = menuBackgroundLightTexture != 0 ? menuBackgroundLightTexture : menuBackgroundTexture;
    if (backgroundTexture) {
        drawTiledBackground(backgroundTexture, screenW, screenH);
    }

    const char* question = tr("Are you sure you want to delete this world forever?",
                              "Вы точно хотите удалить этот мир навсегда?",
                              "このワールドを完全に削除しますか？");
    drawMinecraftTextCentered(question, screenW * 0.5f, screenH * 0.30f, 2.0f, screenW, screenH,
                              glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));

    for (int i = 0; i < DELETE_CONFIRM_BUTTON_COUNT; ++i) {
        deleteConfirmButtons[i].updateAbsolute(screenW, screenH);

        const bool hovered = isMouseOverButton(deleteConfirmButtons[i], mouseX, mouseY);
        unsigned int tex = (hovered && menuButtonHighlightTexture) ? menuButtonHighlightTexture : menuButtonTexture;
        drawRectangle(deleteConfirmButtons[i].absX, deleteConfirmButtons[i].absY,
                      deleteConfirmButtons[i].absW, deleteConfirmButtons[i].absH, tex, screenW, screenH);
        drawMinecraftTextCentered(deleteConfirmButtons[i].label,
                                  deleteConfirmButtons[i].absX + deleteConfirmButtons[i].absW * 0.5f,
                                  deleteConfirmButtons[i].absY + deleteConfirmButtons[i].absH * 0.52f,
                                  fitMinecraftButtonTextScale(deleteConfirmButtons[i].label,
                                                              deleteConfirmButtons[i].absW,
                                                              deleteConfirmButtons[i].absH),
                                  screenW, screenH, getMenuTextColor(hovered));
    }

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

void handleDeleteWorldConfirmMenuClick(GLFWwindow* window, int button) {
    if (button != GLFW_MOUSE_BUTTON_LEFT) return;

    double mx, my;
    glfwGetCursorPos(window, &mx, &my);
    for (int i = 0; i < DELETE_CONFIRM_BUTTON_COUNT; ++i) {
        if (mx < deleteConfirmButtons[i].absX || mx > deleteConfirmButtons[i].absX + deleteConfirmButtons[i].absW ||
            my < deleteConfirmButtons[i].absY || my > deleteConfirmButtons[i].absY + deleteConfirmButtons[i].absH) {
            continue;
        }

        deleteConfirmButtons[i].clicked = true;
        soundManager.playUISound("ui");
        if (i == 0) {
            deleteSelectedWorld();
        }
        currentState = GameState::WORLD_SELECT_MENU;
        deleteConfirmButtons[i].clicked = false;
        break;
    }
}
void renderLanguageMenu(int screenW, int screenH) {
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    const unsigned int darkTexture = menuBackgroundDarkTexture != 0 ? menuBackgroundDarkTexture : menuBackgroundTexture;
    const unsigned int lightTexture = menuBackgroundLightTexture != 0 ? menuBackgroundLightTexture : menuBackgroundTexture;
    const float topStripHeight = 120.0f;
    const float bottomStripHeight = 192.0f;
    const float listTop = topStripHeight;
    const float listBottom = screenH - bottomStripHeight;
    languageListState.x = screenW * 0.29f;
    languageListState.y = listTop + 12.0f;
    languageListState.w = screenW * 0.42f;
    languageListState.h = std::max(64.0f, listBottom - listTop - 8.0f);
    languageListState.rowHeight = 78.0f;
    {
        const float contentHeight = languageMenuEntries.size() * languageListState.rowHeight;
        const float verticalOffset = contentHeight < languageListState.h ? (languageListState.h - contentHeight) * 0.5f : 0.0f;
        languageListState.hoveredIndex = isInsideRect(static_cast<float>(mouseX), static_cast<float>(mouseY), languageListState.x, languageListState.y, languageListState.w, languageListState.h)
            ? static_cast<int>((static_cast<float>(mouseY) - languageListState.y - verticalOffset + languageListState.scroll) / languageListState.rowHeight)
            : -1;
    }
    if (languageListState.hoveredIndex < 0 || languageListState.hoveredIndex >= static_cast<int>(languageMenuEntries.size())) languageListState.hoveredIndex = -1;

    if (darkTexture) {
        drawTiledBackground(darkTexture, screenW, screenH);
    }
    if (lightTexture) {
        drawTiledBackground(lightTexture, screenW, screenH, 0.0f, 0.0f, static_cast<float>(screenW), topStripHeight);
        drawTiledBackground(lightTexture, screenW, screenH, 0.0f, screenH - bottomStripHeight, static_cast<float>(screenW), bottomStripHeight);
    }

    drawMinecraftTextCentered(tr("Language", "Язык", "言語"), screenW * 0.5f, 60.0f, 3.0f, screenW, screenH, glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
    renderMenuList(languageListState, languageMenuEntries, screenW, screenH);

    const int i = 0;
    unsigned int tex = menuButtonTexture;
    const bool hovered = isMouseOverButton(languageButtons[i], mouseX, mouseY);
    if (menuButtonHighlightTexture && hovered) {
        tex = menuButtonHighlightTexture;
    }

    drawRectangle(languageButtons[i].absX, languageButtons[i].absY, languageButtons[i].absW, languageButtons[i].absH, tex, screenW, screenH);
    drawMinecraftTextCentered(
        languageButtons[i].label,
        languageButtons[i].absX + languageButtons[i].absW * 0.5f,
        languageButtons[i].absY + languageButtons[i].absH * 0.52f,
        fitMinecraftButtonTextScale(languageButtons[i].label, languageButtons[i].absW, languageButtons[i].absH),
        screenW,
        screenH,
        getMenuTextColor(hovered)
    );

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

void handleLanguageMenuClick(GLFWwindow* window, int button) {
    if (button != GLFW_MOUSE_BUTTON_LEFT) return;

    double mx, my;
    glfwGetCursorPos(window, &mx, &my);
    int appliedIndex = -1;
    if (handleMenuListClick(languageListState, languageMenuEntries, mx, my, glfwGetTime(), appliedIndex)) {
        if (appliedIndex >= 0) {
            soundManager.playUISound("ui");
            applyLanguageSelection(appliedIndex);
        }
        return;
    }
    if (mx >= languageButtons[0].absX && mx <= languageButtons[0].absX + languageButtons[0].absW &&
        my >= languageButtons[0].absY && my <= languageButtons[0].absY + languageButtons[0].absH) {
        soundManager.playUISound("ui");
        if (languageListState.selectedIndex >= 0) applyLanguageSelection(languageListState.selectedIndex);
        currentState = GameState::MAIN_MENU;
    }
}

void updateMainMenuOptions(GLFWwindow* window) {
    static bool escWasPressed = false;
    int w = 0, h = 0;
    glfwGetWindowSize(window, &w, &h);
    updateOptionsLayout(w, h);
    
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
        if (!escWasPressed) {
            currentState = GameState::MAIN_MENU; // Возврат в главное меню
        }
        escWasPressed = true;
    } else {
        escWasPressed = false;
    }
}

void updateOptionsLayout(int screenW, int screenH) {
    const float yOffset = screenH * 0.10f;
    const float topY = screenH * 0.15f;
    const float buttonW = OPTIONS_BUTTON_W;
    const float buttonH = OPTIONS_BUTTON_H;
    const float colGap = 44.0f * OPTIONS_UI_SCALE;
    const float rowGap = 34.0f * OPTIONS_UI_SCALE;
    const float leftX = screenW * 0.5f - colGap * 0.5f - buttonW;
    const float rightX = screenW * 0.5f + colGap * 0.5f;

    // FOV в левом верхнем блоке
    if (!optionsSliders.empty()) {
        optionsSliders[0].relX = (leftX + buttonW * 0.5f) / screenW;
        optionsSliders[0].relY = (topY + yOffset) / screenH;
        optionsSliders[0].relW = buttonW / screenW;
        optionsSliders[0].relH = buttonH / screenH;
        updateSliderPosition(optionsSliders[0], screenW, screenH);
    }

    // Difficulty справа от FOV
    optionsDifficultyButton.label = tr("Difficulty: Hard", "Сложность: Сложно", "難易度: ハード");
    optionsDifficultyButton.setAbsolute(rightX, topY - buttonH * 0.5f + yOffset, buttonW, buttonH);

    // Структура как на скриншоте
    // Одиночная кнопка справа под Difficulty
    optionsRow2Buttons[4].setAbsolute(rightX, optionsDifficultyButton.absY + buttonH + rowGap, buttonW, buttonH, "Super Secret Settings...");

    // Две колонки ниже
    const float startRowsY = optionsRow2Buttons[4].absY + buttonH + rowGap;
    const char* leftLabels[4] = { "Music & Sounds...", "Video Settings...", "Language...", "Resource Packs..." };
    const char* rightLabels[4] = { "Broadcast Settings...", "Controls...", "Multiplayer Settings...", "Snooper Settings..." };
    for (int i = 0; i < 4; ++i) {
        const float rowY = startRowsY + i * (buttonH + rowGap * 0.55f);
        optionsRow1Buttons[i].setAbsolute(leftX, rowY, buttonW, buttonH, leftLabels[i]);
        optionsRow2Buttons[i].setAbsolute(rightX, rowY, buttonW, buttonH, rightLabels[i]);
    }

    const float doneW = 560.0f * OPTIONS_UI_SCALE;
    const float doneH = 50.0f * OPTIONS_UI_SCALE;
    optionsDoneButton.setAbsolute((screenW - doneW) * 0.5f, optionsRow1Buttons[3].absY + buttonH + 46.0f * OPTIONS_UI_SCALE, doneW, doneH, tr("Done", "Готово", "完了"));
}

void handleWorldSelectMenuClick(GLFWwindow* window, int button) {
    if (button != GLFW_MOUSE_BUTTON_LEFT) return;

    double mx, my;
    glfwGetCursorPos(window, &mx, &my);
    int appliedIndex = -1;
    if (handleMenuListClick(worldListState, worldMenuEntries, mx, my, glfwGetTime(), appliedIndex)) {
        if (appliedIndex >= 0 && appliedIndex < static_cast<int>(availableWorlds.size())) {
            soundManager.playUISound("ui");
            loadGame();
        }
        return;
    }
    for (int i = 0; i < WORLD_SELECT_BUTTON_COUNT; ++i) {
        if (mx < worldButtons[i].absX || mx > worldButtons[i].absX + worldButtons[i].absW ||
            my < worldButtons[i].absY || my > worldButtons[i].absY + worldButtons[i].absH) {
            continue;
        }

        // ДОБАВЛЕНО: проверяем, доступна ли кнопка
        if (!isWorldButtonEnabled(i)) {
            return; // Игнорируем клик по заблокированной кнопке
        }

        worldButtons[i].clicked = true;
        soundManager.playUISound("ui");
        if (i == 0) {
            if (worldListState.selectedIndex >= 0 && worldListState.selectedIndex < static_cast<int>(availableWorlds.size())) {
                loadGame();
            }
        } else if (i == 2) {
            currentState = GameState::DELETE_WORLD_CONFIRM_MENU;
        } else if (i == 3) {
            startNewGame();
        } else if (i == 5) {
            currentState = GameState::MAIN_MENU;
        } else {
            // Остальные кнопки пока заглушки
        }
        worldButtons[i].clicked = false;
        break;
    }
}

void handleMainMenuClick(GLFWwindow* window, int button) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        int w, h;
        glfwGetWindowSize(window, &w, &h);
        double mx, my;
        glfwGetCursorPos(window, &mx, &my);
        for (int i = 0; i < MAIN_MENU_BUTTON_COUNT; ++i) {
            if (mx >= buttons[i].absX && mx <= buttons[i].absX + buttons[i].absW &&
                my >= buttons[i].absY && my <= buttons[i].absY + buttons[i].absH) {
                buttons[i].clicked = true;
                soundManager.playUISound("ui");
                if (i == 0) { // Singleplayer
                    refreshWorldMenuEntries();
                    currentState = GameState::WORLD_SELECT_MENU;
                } else if (i == 4) { // Exit
                    glfwSetWindowShouldClose(window, GLFW_TRUE);
                } else if (i == 1) { // Multiplayer
                    // Пока заглушка
                } else if (i == 2) { // Mods and resource packs
                    // Пока заглушка
                } else if (i == 3) { // Options
                    currentState = GameState::MAIN_MENU_OPTIONS;
                } else if (i == 5) {
                    refreshLanguageMenuEntries();
                    currentState = GameState::LANGUAGE_MENU;
                }
                
                buttons[i].clicked = false;
            }
        }
    }
}

void updateHunger(float deltaTime) {
    if (deltaTime <= 0.0f || !gameStarted || !movementEnabled) return;

    while (playerExhaustion >= 4.0f) {
        playerExhaustion -= 4.0f;
        if (playerSaturation > 0.0f) playerSaturation = std::max(0.0f, playerSaturation - 1.0f);
        else playerFood = std::max(0, playerFood - 1);
    }

    if (playerFood >= 18 && playerHealth < MAX_PLAYER_HEALTH) {
        naturalRegenerationTimer += deltaTime;
        starvationTimer = 0.0f;
        if (naturalRegenerationTimer >= 4.0f) {
            naturalRegenerationTimer -= 4.0f;
            playerHealth = std::min(MAX_PLAYER_HEALTH, playerHealth + 1);
            playerExhaustion += 6.0f;
        }
    } else naturalRegenerationTimer = 0.0f;

    if (playerFood == 0 && playerHealth > 1) {
        starvationTimer += deltaTime;
        if (starvationTimer >= 4.0f) {
            starvationTimer -= 4.0f;
            if (invulnerabilityTimer <= 0.0f) {
                playerHealth = std::max(1, playerHealth - 1);
                invulnerabilityTimer = INVULNERABILITY_DURATION;
                soundManager.playPlayerSound("hurt", true);
            }
        }
    } else starvationTimer = 0.0f;
}
void updateGame(GLFWwindow* window, float deltaTime) {
    if (invulnerabilityTimer > 0.0f) {
        invulnerabilityTimer = std::max(0.0f, invulnerabilityTimer - deltaTime);
    }
    
    if (currentState == GameState::LOADING_GAME) {
        loadingTimer += deltaTime;
        updateChunksAroundCamera(cameraPos, isLoadingGame);
        buildChunkMeshesNearCamera(24); // максимальная скорость во время загрузки мира
        if (areChunksReady()) {
            if (!playerPlaced) {
                placePlayerOnGround();
                playerPlaced = true;
            }
            movementEnabled = true;
            fastChunkLoadingMode = false;
            currentState = GameState::IN_GAME;
        }
        updateMusic();
    } 
    else if (currentState == GameState::IN_GAME) {
        updateChunksAroundCamera(cameraPos, isLoadingGame);
        buildChunkMeshesNearCamera(1);
        processInputInGame(window, deltaTime);
        updateHunger(deltaTime);
        updateMusic();
        updateMood(deltaTime);
    }
    else if (currentState == GameState::CREATIVE_INVENTORY) {
        // В инвентаре мир продолжает обновляться (чанки, музыка, настроение)
        // Но игрок не двигается (движение отключено в processInputInGame)
        updateChunksAroundCamera(cameraPos, isLoadingGame);
        buildChunkMeshesNearCamera(1);
        processInputInGame(window, deltaTime);
        updateHunger(deltaTime);
        updateMusic();
        updateMood(deltaTime);
    }
}

void processInputInGame(GLFWwindow* window, float deltaTime) {
    static bool escWasPressed = false;
    static bool eWasPressed = false;

    static bool f5WasPressed = false;
    bool f5Pressed = glfwGetKey(window, GLFW_KEY_F5) == GLFW_PRESS;
    if (f5Pressed && !f5WasPressed) {
        cameraMode = (cameraMode == CameraMode::FirstPerson) ? CameraMode::ThirdPersonBack : CameraMode::FirstPerson;
    }
    f5WasPressed = f5Pressed;

    // Обработка ESC
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
        if (!escWasPressed) {
            if (currentState == GameState::CREATIVE_INVENTORY) {
                currentState = GameState::IN_GAME;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                glfwGetCursorPos(window, &lastX, &lastY);
                firstMouse = true;
            } else if (currentState == GameState::IN_GAME) {
                gamePaused = true;
                currentState = GameState::PAUSE_MENU;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }
        }
        escWasPressed = true;
    } else {
        escWasPressed = false;
    }

    // Обработка клавиши E (инвентарь)
    if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS) {
        if (!eWasPressed) {
            if (currentState == GameState::IN_GAME) {
                currentState = GameState::CREATIVE_INVENTORY;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            } else if (currentState == GameState::CREATIVE_INVENTORY) {
                currentState = GameState::IN_GAME;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                glfwGetCursorPos(window, &lastX, &lastY);
                firstMouse = true;
            }
        }
        eWasPressed = true;
    } else {
        eWasPressed = false;
    }

    const bool inventoryOpen = (currentState == GameState::CREATIVE_INVENTORY);
    if (currentState != GameState::IN_GAME && !inventoryOpen) return;
    if (!movementEnabled) return;

    static bool pWasPressed = false;
    bool pPressed = glfwGetKey(window, GLFW_KEY_P) == GLFW_PRESS;
    if (pPressed && !pWasPressed) {
        isRaining = !isRaining;
    }
    pWasPressed = pPressed;

    // Определение состояния воды
    glm::vec3 feetPosCheck = cameraPos - glm::vec3(0.0f, EYE_HEIGHT, 0.0f);
    
    bool headInWater = getBlockAt(floor(cameraPos.x), floor(cameraPos.y), floor(cameraPos.z)) == 5;
    bool chestInWater = getBlockAt(floor(cameraPos.x), floor(cameraPos.y - 0.6f), floor(cameraPos.z)) == 5;
    bool waistInWater = getBlockAt(floor(cameraPos.x), floor(cameraPos.y - 1.1f), floor(cameraPos.z)) == 5;
    bool feetInWater = getBlockAt(floor(feetPosCheck.x), floor(feetPosCheck.y + 0.1f), floor(feetPosCheck.z)) == 5;
    
    bool inWater = feetInWater || waistInWater || chestInWater || headInWater;
    bool fullySubmerged = headInWater && chestInWater;
    bool atWaterSurface = (waistInWater || chestInWater) && !headInWater;
    bool touchingWater = feetInWater && !waistInWater;
    
    static bool wasInWaterLastFrame = false;

    // Параметры воды
    const float WATER_DRAG = 0.8f;           // Сопротивление воды горизонтальное
    const float WATER_GRAVITY = -8.0f;       // Гравитация в воде (слабее)
    const float MAX_WATER_SPEED_UP = 1.5f;   // Макс. скорость всплытия
    const float MAX_WATER_SPEED_DOWN = -1.5f; // Макс. скорость погружения
    
    // Горизонтальное движение не зависит от вертикального угла камеры.
    // Иначе при взгляде вверх/вниз компонент Y камеры уменьшает скорость по XZ.
    const glm::vec3 horizontalForward = glm::normalize(glm::vec3(cameraFront.x, 0.0f, cameraFront.z));
    const glm::vec3 horizontalRight = glm::normalize(glm::cross(horizontalForward, cameraUp));
    glm::vec3 moveDir(0.0f);
    if (!inventoryOpen) {
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) moveDir += horizontalForward;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) moveDir -= horizontalForward;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) moveDir -= horizontalRight;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) moveDir += horizontalRight;
    }

    bool moving = glm::length(moveDir) > 0.1f;
    if (moving) moveDir = glm::normalize(moveDir);

    // Sprint uses Left Ctrl and is unavailable when food is critically low.
    const bool isSprinting = !inventoryOpen && moving &&
        glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS && playerFood > 6;

    // Базовая скорость ходьбы
    float walkSpeed = WALK_SPEED * (isSprinting ? 1.3f : 1.0f);
    
    // В воде скорость снижена
    if (inWater) {
        walkSpeed = WALK_SPEED * 0.4f;  // Скорость в воде ~40%
    } else if (touchingWater) {
        walkSpeed = WALK_SPEED * 0.7f;  // Касание воды
    }
    
    glm::vec3 desiredMove = moveDir * walkSpeed * deltaTime;
    
    // Прыжок/всплытие/ныряние
    const bool wantsJump = !inventoryOpen && glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
    const bool jumpPressedThisFrame = wantsJump && !jumpKeyWasPressed;
    jumpKeyWasPressed = wantsJump;

    if (wantsJump && isOnGround) {
        heldJumpRepeatTimer = std::max(0.0f, heldJumpRepeatTimer - deltaTime);
    } else if (!wantsJump) {
        heldJumpRepeatTimer = 0.0f;
    }

    const bool wantsDive = !inventoryOpen && glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
    
    // =========================================================
    // ВЕРТИКАЛЬНАЯ ФИЗИКА (ВОДА) - БЕЗ АВТОМАТИЧЕСКОГО ВСПЛЫТИЯ
    // =========================================================
    if (inWater) {
        // Применяем сопротивление воды к горизонтальному движению
        desiredMove *= 0.6f;
        
        if (fullySubmerged) {
            // Полностью под водой
            if (wantsJump) {
                // Всплытие при нажатии Space
                playerVelocity.y += 10.0f * deltaTime;
                if (playerVelocity.y > MAX_WATER_SPEED_UP) playerVelocity.y = MAX_WATER_SPEED_UP;
            } else if (wantsDive) {
                // Ныряние вниз при нажатии Shift
                playerVelocity.y -= 10.0f * deltaTime;
                if (playerVelocity.y < MAX_WATER_SPEED_DOWN) playerVelocity.y = MAX_WATER_SPEED_DOWN;
            } else {
                // НЕТ АВТОМАТИЧЕСКОГО ВСПЛЫТИЯ!
                // Применяем только гравитацию и сопротивление
                playerVelocity.y += WATER_GRAVITY * deltaTime;
                playerVelocity.y *= (1.0f - WATER_DRAG * deltaTime);
            }
            
        } else if (atWaterSurface) {
            // На поверхности воды (голова над водой)
            if (wantsJump) {
                // Прыжок на поверхности (как ластами)
                if (playerVelocity.y <= 0.1f) {
                    playerVelocity.y = JUMP_POWER * 0.6f;
                } else {
                    playerVelocity.y += 8.0f * deltaTime;
                }
                if (playerVelocity.y > MAX_WATER_SPEED_UP) playerVelocity.y = MAX_WATER_SPEED_UP;
            } else if (wantsDive) {
                // Ныряние под воду
                playerVelocity.y -= 8.0f * deltaTime;
                if (playerVelocity.y < MAX_WATER_SPEED_DOWN) playerVelocity.y = MAX_WATER_SPEED_DOWN;
            } else {
                // На поверхности без действий - тонем или стоим на месте
                // Применяем слабую гравитацию
                playerVelocity.y += WATER_GRAVITY * 0.5f * deltaTime;
                playerVelocity.y *= (1.0f - WATER_DRAG * deltaTime);
                
                // Ограничиваем, чтобы не уйти слишком глубоко
                if (playerVelocity.y < -0.8f) playerVelocity.y = -0.8f;
            }
            
        } else if (waistInWater || chestInWater) {
            // Частично в воде (пояс или грудь)
            if (wantsJump) {
                // Всплытие при прыжке
                playerVelocity.y += 7.0f * deltaTime;
                if (playerVelocity.y > MAX_WATER_SPEED_UP) playerVelocity.y = MAX_WATER_SPEED_UP;
            } else if (wantsDive && !isOnGround) {
                // Ныряние
                playerVelocity.y -= 7.0f * deltaTime;
                if (playerVelocity.y < MAX_WATER_SPEED_DOWN) playerVelocity.y = MAX_WATER_SPEED_DOWN;
            } else {
                // НЕТ АВТОМАТИЧЕСКОГО ВСПЛЫТИЯ
                // Применяем только гравитацию
                playerVelocity.y += WATER_GRAVITY * 0.7f * deltaTime;
                
                // Ограничиваем скорость падения в воде
                if (playerVelocity.y < MAX_WATER_SPEED_DOWN) playerVelocity.y = MAX_WATER_SPEED_DOWN;
            }
        }
        
        // Ограничение вертикальной скорости в воде
        playerVelocity.y = glm::clamp(playerVelocity.y, MAX_WATER_SPEED_DOWN, MAX_WATER_SPEED_UP);
        
        // В воде нет урона от падения
        fallDistance = 0.0f;
        
    } else {
        // =========================================================
        // ВЕРТИКАЛЬНАЯ ФИЗИКА (НА СУШЕ)
        // =========================================================
        
        const bool canStartJump = jumpPressedThisFrame || heldJumpRepeatTimer <= 0.0f;
        if (wantsJump && canStartJump && isOnGround) {
            playerVelocity.y = JUMP_POWER;
            isOnGround = false;
            heldJumpRepeatTimer = HELD_JUMP_REPEAT_DELAY;
            playerExhaustion += 0.05f;
            soundManager.playPlayerSound("step", gameStarted);
        }
        
        playerVelocity.y += GRAVITY * deltaTime;
        
        // Терминальная скорость падения
        const float MAX_FALL_SPEED = -54.0f;
        if (playerVelocity.y < MAX_FALL_SPEED) playerVelocity.y = MAX_FALL_SPEED;
    }
    
    // =========================================================
    // ПРИМЕНЕНИЕ КОЛЛИЗИЙ
    // =========================================================
    glm::vec3 delta = desiredMove;
    delta.y = playerVelocity.y * deltaTime;
    
    glm::vec3 feetPos = cameraPos - glm::vec3(0.0f, EYE_HEIGHT, 0.0f);
    glm::vec3 actualDelta = applyCollision(feetPos, delta);

    // Сохраняем горизонтальную скорость
    if (deltaTime > 0.00001f) {
        playerVelocity.x = actualDelta.x / deltaTime;
        playerVelocity.z = actualDelta.z / deltaTime;
    } else {
        playerVelocity.x = 0.0f;
        playerVelocity.z = 0.0f;
    }

    feetPos += actualDelta;
    cameraPos = feetPos + glm::vec3(0.0f, EYE_HEIGHT, 0.0f);

    const float horizontalDistance = glm::length(glm::vec2(actualDelta.x, actualDelta.z));
    if (horizontalDistance > 0.0f && isOnGround) {
        playerExhaustion += horizontalDistance * (isSprinting ? 0.1f : 0.01f);
    }
    
    // Защита от падения сквозь мир
    if (feetPos.y < -10.0f) {
        feetPos.y = 0.0f;
        cameraPos = feetPos + glm::vec3(0, EYE_HEIGHT, 0);
        playerVelocity = glm::vec3(0.0f);
        isOnGround = true;
        applyDamage(10);
    }

    // =========================================================
    // ЗВУКИ ШАГОВ
    // =========================================================
    static bool wasStepSoundActive = false;
    static float stepGroundGraceTimer = 0.0f;

    if (isOnGround) {
        stepGroundGraceTimer = STEP_GROUND_GRACE_TIME;
    } else {
        stepGroundGraceTimer = std::max(0.0f, stepGroundGraceTimer - deltaTime);
    }

    bool hasHorizontalStepMovement = glm::length(glm::vec2(actualDelta.x, actualDelta.z)) > 0.0001f;
    bool canPlayStepSound = (isOnGround || stepGroundGraceTimer > 0.0f) && moving && hasHorizontalStepMovement && !inWater;

    if (canPlayStepSound) {
        if (!wasStepSoundActive) {
            stepSoundTimer = STEP_SOUND_INTERVAL;
        }

        stepSoundTimer += deltaTime;
        if (stepSoundTimer >= STEP_SOUND_INTERVAL) {
            stepSoundTimer -= STEP_SOUND_INTERVAL;
            int blockBelow = getBlockUnderCamera(cameraPos, feetPos);
            if (blockBelow != 0 && blockBelow != 5) {
                soundManager.play(blockBelow, "step", gameStarted);
            }
        }
    } else if (!moving || inWater) {
        stepSoundTimer = 0.0f;
    }

    wasStepSoundActive = canPlayStepSound;
    
    // Звуки входа/выхода из воды
    static bool wasInWaterSound = false;
    if (inWater && !wasInWaterSound) {
        soundManager.play(5, "step", gameStarted);
    } else if (!inWater && wasInWaterSound) {
        soundManager.play(5, "step", gameStarted);
    }
    wasInWaterSound = inWater;
    wasInWaterLastFrame = inWater;

    // =========================================================
    // ВЫБОР СЛОТА ХОТБАРА
    // =========================================================
    if (!inventoryOpen) {
        for (int i = 0; i < 9; ++i) {
            if (glfwGetKey(window, GLFW_KEY_1 + i) == GLFW_PRESS) {
                currentHotbarSlot = i;
                int blockFromHotbar = playerInventoryItems[27 + currentHotbarSlot].blockType;
                if (blockFromHotbar != 0) {
                    currentBlockType = blockFromHotbar;
                }
            }
        }
    }
}

void updateGameplayCamera() {
    glm::vec3 feetPos = cameraPos - glm::vec3(0.0f, EYE_HEIGHT, 0.0f);
    gameplayRayOrigin = cameraPos;
    gameplayRayDir = cameraFront;
    renderCameraPos = cameraPos;
    if (cameraMode == CameraMode::ThirdPersonBack) {
        // Центр третьего лица — голова/глаза игрока, как в Minecraft.
        glm::vec3 headCenter = feetPos + glm::vec3(0.0f, EYE_HEIGHT, 0.0f);

        glm::vec3 lookDir = cameraFront;
        if (glm::length(lookDir) < 0.001f) {
            lookDir = glm::vec3(0.0f, 0.0f, -1.0f);
        } else {
            lookDir = glm::normalize(lookDir);
        }

        renderCameraPos = headCenter - lookDir * thirdPersonDistance;
    }
}

void initPlayerRenderer() {
    playerTexHead = loadTextureStrip("textures/entity/player/head.png", true);
    playerTexBody = loadTextureStrip("textures/entity/player/body.png", true);
    playerTexArmL = loadTextureStrip("textures/entity/player/arm_left.png", true);
    playerTexArmR = loadTextureStrip("textures/entity/player/arm_right.png", true);
    playerTexLegL = loadTextureStrip("textures/entity/player/leg_left.png", true);
    playerTexLegR = loadTextureStrip("textures/entity/player/leg_right.png", true);
    underwaterOverlayTexture = loadTextureStrip("textures/environment/underwater.png", true);
    auto setupPlayerTex = [](unsigned int tex) {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        // Отключаем mipmap-уровни для скина, чтобы в движении не было "плавающих" пикселей.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    };
    setupPlayerTex(playerTexHead);
    setupPlayerTex(playerTexBody);
    setupPlayerTex(playerTexArmL);
    setupPlayerTex(playerTexArmR);
    setupPlayerTex(playerTexLegL);
    setupPlayerTex(playerTexLegR);
    if (underwaterOverlayTexture) {
        glBindTexture(GL_TEXTURE_2D, underwaterOverlayTexture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    glGenVertexArrays(1, &playerVAO);
    glGenBuffers(1, &playerVBO);
}

void renderPlayerModel(const glm::vec3& feetPos, const glm::vec3& lookDir, float currentTime) {
    (void)currentTime;
    glUniform1i(u_useBiomeTint_location, 0);
    static float bodyYaw = 0.0f;

    (void)lookDir;
    // Используем только yaw камеры: это исключает любые влияния коллизий/скольжения/диагональных входов.
    // При yaw = -90° (вперёд по -Z) тело имеет нулевой разворот модели.
    bodyYaw = glm::radians(yaw + 270.0f);
    if (!playerVAO) return;

    int sampleX = static_cast<int>(std::floor(feetPos.x));
    int sampleZ = static_cast<int>(std::floor(feetPos.z));
    int sampleYFeet = static_cast<int>(std::floor(feetPos.y + 0.2f));
    int sampleYBody = static_cast<int>(std::floor(feetPos.y + 1.0f));
    int sampleYHead = static_cast<int>(std::floor(feetPos.y + 1.6f));
    uint8_t localBlockLight = std::max({
        getBlockLightAt(sampleX, sampleYFeet, sampleZ),
        getBlockLightAt(sampleX, sampleYBody, sampleZ),
        getBlockLightAt(sampleX, sampleYHead, sampleZ)
    });
    float playerBlockLight = static_cast<float>(localBlockLight) / static_cast<float>(MAX_LIGHT);

    auto pushFace = [&](std::vector<float>& verts, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 n,
                       float u0, float v0, float u1, float v1) {
        float face[] = {
            a.x,a.y,a.z,u0,v1,n.x,n.y,n.z,1,playerBlockLight,   // Исправлено: v1 вместо v0
            b.x,b.y,b.z,u1,v1,n.x,n.y,n.z,1,playerBlockLight,
            c.x,c.y,c.z,u1,v0,n.x,n.y,n.z,1,playerBlockLight,
            c.x,c.y,c.z,u1,v0,n.x,n.y,n.z,1,playerBlockLight,
            d.x,d.y,d.z,u0,v0,n.x,n.y,n.z,1,playerBlockLight,
            a.x,a.y,a.z,u0,v1,n.x,n.y,n.z,1,playerBlockLight
        };
        verts.insert(verts.end(), std::begin(face), std::end(face));
    };

    struct UVRect { float u0, v0, u1, v1; };
    
    auto rotateAroundFeetY = [&](const glm::vec3& p) {
        float s = std::sin(bodyYaw);
        float c = std::cos(bodyYaw);
        glm::vec3 rel = p - feetPos;
        return feetPos + glm::vec3(rel.x * c - rel.z * s, rel.y, rel.x * s + rel.z * c);
    };

    auto rotateNormalY = [&](const glm::vec3& n) {
        float s = std::sin(bodyYaw);
        float c = std::cos(bodyYaw);
        return glm::vec3(n.x * c - n.z * s, n.y, n.x * s + n.z * c);
    };

    auto drawBox = [&](glm::vec3 center, glm::vec3 size, unsigned int tex, const std::array<UVRect, 6>& uv) {
        float x0 = center.x - size.x * 0.5f;
        float x1 = center.x + size.x * 0.5f;
        float y0 = center.y;
        float y1 = center.y + size.y;
        float z0 = center.z - size.z * 0.5f;
        float z1 = center.z + size.z * 0.5f;
        
        glm::vec3 p000 = rotateAroundFeetY({x0,y0,z0});
        glm::vec3 p001 = rotateAroundFeetY({x0,y0,z1});
        glm::vec3 p010 = rotateAroundFeetY({x0,y1,z0});
        glm::vec3 p011 = rotateAroundFeetY({x0,y1,z1});
        glm::vec3 p100 = rotateAroundFeetY({x1,y0,z0});
        glm::vec3 p101 = rotateAroundFeetY({x1,y0,z1});
        glm::vec3 p110 = rotateAroundFeetY({x1,y1,z0});
        glm::vec3 p111 = rotateAroundFeetY({x1,y1,z1});

        std::vector<float> v;
        v.reserve(36 * 10);
        
        // Левая грань (X-)
        pushFace(v, p000, p001, p011, p010, rotateNormalY({-1,0,0}), uv[0].u0, uv[0].v0, uv[0].u1, uv[0].v1);
        // Передняя грань (Z+)
        pushFace(v, p101, p001, p011, p111, rotateNormalY({0,0,1}), uv[1].u0, uv[1].v0, uv[1].u1, uv[1].v1);
        // Правая грань (X+)
        pushFace(v, p101, p100, p110, p111, rotateNormalY({1,0,0}), uv[2].u0, uv[2].v0, uv[2].u1, uv[2].v1);
        // Задняя грань (Z-)
        pushFace(v, p000, p100, p110, p010, rotateNormalY({0,0,-1}), uv[3].u0, uv[3].v0, uv[3].u1, uv[3].v1);
        // Верхняя грань (Y+)
        pushFace(v, p011, p111, p110, p010, rotateNormalY({0,1,0}), uv[4].u0, uv[4].v0, uv[4].u1, uv[4].v1);
        // Нижняя грань (Y-)
        pushFace(v, p101, p001, p000, p100, rotateNormalY({0,-1,0}), uv[5].u0, uv[5].v0, uv[5].u1, uv[5].v1);
        
        glBindTexture(GL_TEXTURE_2D, tex);
        glBindVertexArray(playerVAO);
        glBindBuffer(GL_ARRAY_BUFFER, playerVBO);
        glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(float), v.data(), GL_DYNAMIC_DRAW);
        
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(3 * sizeof(float)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(5 * sizeof(float)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(8 * sizeof(float)));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(9 * sizeof(float)));
        glEnableVertexAttribArray(4);
        
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(v.size() / 10));
    };
    
    float y = feetPos.y;
    
    const std::array<UVRect, 6> headUv = {{
        {0.0f/48.0f, 0.0f/8.0f,  8.0f/48.0f, 1.0f},
        {8.0f/48.0f, 0.0f/8.0f, 16.0f/48.0f, 1.0f},
        {16.0f/48.0f,0.0f/8.0f, 24.0f/48.0f, 1.0f},
        {24.0f/48.0f,0.0f/8.0f, 32.0f/48.0f, 1.0f},
        {32.0f/48.0f,0.0f/8.0f, 40.0f/48.0f, 1.0f},
        {40.0f/48.0f,0.0f/8.0f, 48.0f/48.0f, 1.0f}
    }};

    const std::array<UVRect, 6> limbUv = {{
        {0.0f/24.0f, 0.0f/12.0f,  4.0f/24.0f, 1.0f},
        {4.0f/24.0f, 0.0f/12.0f,  8.0f/24.0f, 1.0f},
        {8.0f/24.0f, 0.0f/12.0f, 12.0f/24.0f, 1.0f},
        {12.0f/24.0f,0.0f/12.0f, 16.0f/24.0f, 1.0f},
        {16.0f/24.0f,8.0f/12.0f, 20.0f/24.0f, 1.0f},
        {20.0f/24.0f,8.0f/12.0f, 24.0f/24.0f, 1.0f}
    }};

    const std::array<UVRect, 6> bodyUv = {{
        {0.0f/40.0f, 0.0f/12.0f,  4.0f/40.0f, 1.0f},
        {4.0f/40.0f, 0.0f/12.0f, 12.0f/40.0f, 1.0f},
        {12.0f/40.0f,0.0f/12.0f, 16.0f/40.0f, 1.0f},
        {16.0f/40.0f,0.0f/12.0f, 24.0f/40.0f, 1.0f},
        {24.0f/40.0f,8.0f/12.0f, 32.0f/40.0f, 1.0f},
        {32.0f/40.0f,8.0f/12.0f, 40.0f/40.0f, 1.0f}
    }};
    
    drawBox(glm::vec3(feetPos.x, y + 0.75f, feetPos.z), glm::vec3(0.5f, 0.75f, 0.25f), playerTexBody, bodyUv);
    drawBox(glm::vec3(feetPos.x, y + 1.5f, feetPos.z), glm::vec3(0.5f, 0.5f, 0.5f), playerTexHead, headUv);
    drawBox(glm::vec3(feetPos.x - 0.375f, y + 0.75f, feetPos.z), glm::vec3(0.25f, 0.75f, 0.25f), playerTexArmL, limbUv);
    drawBox(glm::vec3(feetPos.x + 0.375f, y + 0.75f, feetPos.z), glm::vec3(0.25f, 0.75f, 0.25f), playerTexArmR, limbUv);
    drawBox(glm::vec3(feetPos.x - 0.125f, y + 0.0f, feetPos.z), glm::vec3(0.25f, 0.75f, 0.25f), playerTexLegL, limbUv);
    drawBox(glm::vec3(feetPos.x + 0.125f, y + 0.0f, feetPos.z), glm::vec3(0.25f, 0.75f, 0.25f), playerTexLegR, limbUv);
}

struct ChunkFrustum {
    glm::vec4 planes[6];

    explicit ChunkFrustum(const glm::mat4& viewProjection) {
        const glm::vec4 row0(viewProjection[0][0], viewProjection[1][0], viewProjection[2][0], viewProjection[3][0]);
        const glm::vec4 row1(viewProjection[0][1], viewProjection[1][1], viewProjection[2][1], viewProjection[3][1]);
        const glm::vec4 row2(viewProjection[0][2], viewProjection[1][2], viewProjection[2][2], viewProjection[3][2]);
        const glm::vec4 row3(viewProjection[0][3], viewProjection[1][3], viewProjection[2][3], viewProjection[3][3]);
        planes[0] = row3 + row0;
        planes[1] = row3 - row0;
        planes[2] = row3 + row1;
        planes[3] = row3 - row1;
        planes[4] = row3 + row2;
        planes[5] = row3 - row2;
    }

    bool intersectsChunk(const glm::ivec2& chunkPos) const {
        const glm::vec3 minCorner(
            static_cast<float>(chunkPos.x * CHUNK_SIZE_X), 0.0f,
            static_cast<float>(chunkPos.y * CHUNK_SIZE_Z));
        const glm::vec3 maxCorner(
            minCorner.x + CHUNK_SIZE_X, static_cast<float>(CHUNK_SIZE_Y),
            minCorner.z + CHUNK_SIZE_Z);

        for (const glm::vec4& plane : planes) {
            const glm::vec3 positive(
                plane.x >= 0.0f ? maxCorner.x : minCorner.x,
                plane.y >= 0.0f ? maxCorner.y : minCorner.y,
                plane.z >= 0.0f ? maxCorner.z : minCorner.z);
            if (glm::dot(plane, glm::vec4(positive, 1.0f)) < 0.0f)
                return false;
        }
        return true;
    }
};

void renderGame(int screenW, int screenH, float currentTime) {
    glm::vec3 sunDir, skyColor;
    float sunIntensity, ambientBase;
    evaluateDayNightCycle(currentTime, sunDir, sunIntensity, ambientBase, skyColor);
    if (isRaining) {
        float dayBlend = glm::clamp((sunIntensity - 0.2f) / 0.8f, 0.0f, 1.0f);
        glm::vec3 rainyDaySky(0.40f, 0.42f, 0.45f);
        glm::vec3 rainyNightSky(0.06f, 0.07f, 0.10f);
        glm::vec3 rainyTarget = glm::mix(rainyNightSky, rainyDaySky, dayBlend);
        skyColor = glm::mix(skyColor, rainyTarget, 0.78f);
        sunIntensity *= 0.55f;
        ambientBase *= (0.60f + 0.20f * dayBlend);
    }

    glClearColor(skyColor.r, skyColor.g, skyColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glm::mat4 model(1.0f);
    updateGameplayCamera();
    glm::vec3 safeRenderCameraPos = renderCameraPos;
    glm::vec3 safeCameraFront = cameraFront;
    if (!std::isfinite(safeRenderCameraPos.x) || !std::isfinite(safeRenderCameraPos.y) || !std::isfinite(safeRenderCameraPos.z)) {
        safeRenderCameraPos = cameraPos;
    }
    if (!std::isfinite(safeCameraFront.x) || !std::isfinite(safeCameraFront.y) || !std::isfinite(safeCameraFront.z) || glm::length(safeCameraFront) < 0.001f) {
        safeCameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
    } else {
        safeCameraFront = glm::normalize(safeCameraFront);
    }
    glm::mat4 view = glm::lookAt(safeRenderCameraPos, safeRenderCameraPos + safeCameraFront, cameraUp);
    
    // ИСПОЛЬЗУЕМ currentFOV ВМЕСТО ФИКСИРОВАННОГО ЗНАЧЕНИЯ 65.0f
    glm::mat4 proj = glm::perspective(glm::radians(currentFOV), 
                                      (float)screenW / screenH, 
                                      0.1f, 
                                      1000.0f);

    glUseProgram(shaderProgram);
    glUniformMatrix4fv(u_modelLoc, 1, GL_FALSE, glm::value_ptr(model));
    glUniformMatrix4fv(u_viewLoc, 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(u_projLoc, 1, GL_FALSE, glm::value_ptr(proj));
    glUniform1f(u_time_location, currentTime);
    glUniform3fv(u_sunDir_location, 1, glm::value_ptr(sunDir));
    glUniform1f(u_sunIntensity_location, sunIntensity);
    glUniform1f(u_ambientBase_location, ambientBase);
    glUniform1i(u_isRain_location, 0);
    renderSkyHorizonGlow(sunDir, view, proj);
    renderStars(currentTime, sunDir, view, proj);
    glUseProgram(shaderProgram);
    renderCelestialBodies(currentTime, sunDir);
    glUniform3fv(u_sunDir_location, 1, glm::value_ptr(sunDir));
    glUniform1f(u_sunIntensity_location, sunIntensity);
    glUniform1f(u_ambientBase_location, ambientBase);
    renderCloudLayer(currentTime);
    renderRainLayer(currentTime);

    // Frustum culling: skip chunks that cannot contribute pixels to this frame.
    // Full-height bounds keep tall structures visible whenever any part can be seen.
    const ChunkFrustum chunkFrustum(proj * view);
    static std::vector<Chunk*> visibleChunks;
    static std::vector<Chunk*> visibleAlphaChunks;
    static std::vector<Chunk*> visibleWaterChunks;
    visibleChunks.clear();
    visibleAlphaChunks.clear();
    visibleWaterChunks.clear();
    visibleChunks.reserve(loadedChunks.size());
    visibleAlphaChunks.reserve(loadedChunks.size());
    visibleWaterChunks.reserve(loadedChunks.size());

    for (auto& entry : loadedChunks) {
        Chunk& chunk = entry.second;
        if (!chunk.meshReady || !chunkFrustum.intersectsChunk(chunk.pos)) continue;
        visibleChunks.push_back(&chunk);
        if (chunk.hasCutoutAlpha || chunk.hasBlendedAlpha)
            visibleAlphaChunks.push_back(&chunk);
        if (chunk.vao[5])
            visibleWaterChunks.push_back(&chunk);
    }

    // Opaque terrain
    for (Chunk* chunk : visibleChunks)
        chunk->render();

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -1.0f);
    for (Chunk* chunk : visibleChunks)
        chunk->renderGrassOverlay();
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    // Cutout alpha blocks write depth; blended alpha blocks are drawn back-to-front.
    for (Chunk* chunk : visibleAlphaChunks)
        chunk->renderAlphaBlocks(true);

    auto chunkDistanceSquared = [&](const Chunk* chunk) {
        const float dx = chunk->pos.x * CHUNK_SIZE_X + CHUNK_SIZE_X * 0.5f - safeRenderCameraPos.x;
        const float dy = 30.0f - safeRenderCameraPos.y;
        const float dz = chunk->pos.y * CHUNK_SIZE_Z + CHUNK_SIZE_Z * 0.5f - safeRenderCameraPos.z;
        return dx * dx + dy * dy + dz * dz;
    };

    std::sort(visibleAlphaChunks.begin(), visibleAlphaChunks.end(),
        [&](const Chunk* a, const Chunk* b) {
            return chunkDistanceSquared(a) > chunkDistanceSquared(b);
        });
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (Chunk* chunk : visibleAlphaChunks)
        chunk->renderAlphaBlocks(false);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    // Water is also limited to visible chunks and sorted back-to-front.
    std::sort(visibleWaterChunks.begin(), visibleWaterChunks.end(),
        [&](const Chunk* a, const Chunk* b) {
            return chunkDistanceSquared(a) > chunkDistanceSquared(b);
        });
    for (Chunk* chunk : visibleWaterChunks)
        chunk->renderWater();

    // Дождь рисуем после геометрии мира, чтобы капли корректно были видны перед камерой.
    renderRainLayer(currentTime);

    // После рендера воды обязательно возвращаем обычный режим шейдера:
    // иначе UV-анимация воды (u_isWater=1) применяется и к модели игрока.
    glUniform1i(u_isWater_location, 0);

    if (cameraMode == CameraMode::ThirdPersonBack) {
        GLboolean cullWasEnabled = glIsEnabled(GL_CULL_FACE);
        if (cullWasEnabled) glDisable(GL_CULL_FACE);
        glm::vec3 feetPos = gameplayRayOrigin - glm::vec3(0.0f, EYE_HEIGHT, 0.0f);
        renderPlayerModel(feetPos, cameraFront, currentTime);
        if (cullWasEnabled) glEnable(GL_CULL_FACE);
    }

    if (isCameraUnderwater()) {
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        renderUnderwaterOverlay(screenW, screenH, currentTime);
        drawDimOverlay(screenW, screenH, 0.16f);
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
    }

    // =========================================================
    // HUD И ИНВЕНТАРЬ
    // =========================================================
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    
    // Хотбар и сердца всегда остаются видимыми; инвентарь рисуется поверх них.
    drawHUD(screenW, screenH, currentTime);

    if (currentState == GameState::CREATIVE_INVENTORY) {
        drawDimOverlay(screenW, screenH, 0.6f);
        renderInventory(screenW, screenH);
    }
    
    // Рисуем прицел только в обычной игре.
    if (currentState != GameState::CREATIVE_INVENTORY && currentState != GameState::PAUSE_MENU) {
        glUseProgram(reticleProgram);
        glBindVertexArray(reticleVAO);
        glDrawArrays(GL_POINTS, 0, 1);
    }
    
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

void initCloudLayer() {
    cloudTexture = loadTextureStrip("textures/environment/clouds.png", true);
    rainTexture = loadTextureStrip("textures/environment/rain.png", true);
    if (rainTexture) {
        glBindTexture(GL_TEXTURE_2D, rainTexture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        // Убираем mip-уровни, чтобы не тянуть чёрный фон с соседних texel при альфа-границах капель.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    }

    const float y = 120.0f;
    const float halfSize = 2048.0f;
    const float uvScale = 8.0f;
    const float vtx[] = {
        -halfSize, y, -halfSize,   0.0f,     0.0f,    0.0f, -1.0f, 0.0f, 0.92f, 0.0f,
         halfSize, y, -halfSize,   uvScale,  0.0f,    0.0f, -1.0f, 0.0f, 0.92f, 0.0f,
         halfSize, y,  halfSize,   uvScale,  uvScale, 0.0f, -1.0f, 0.0f, 0.92f, 0.0f,
         halfSize, y,  halfSize,   uvScale,  uvScale, 0.0f, -1.0f, 0.0f, 0.92f, 0.0f,
        -halfSize, y,  halfSize,   0.0f,     uvScale, 0.0f, -1.0f, 0.0f, 0.92f, 0.0f,
        -halfSize, y, -halfSize,   0.0f,     0.0f,    0.0f, -1.0f, 0.0f, 0.92f, 0.0f,

        -halfSize, y, -halfSize,   0.0f,     0.0f,    0.0f,  1.0f, 0.0f, 0.92f, 0.0f,
        -halfSize, y,  halfSize,   0.0f,     uvScale, 0.0f,  1.0f, 0.0f, 0.92f, 0.0f,
         halfSize, y,  halfSize,   uvScale,  uvScale, 0.0f,  1.0f, 0.0f, 0.92f, 0.0f,
         halfSize, y,  halfSize,   uvScale,  uvScale, 0.0f,  1.0f, 0.0f, 0.92f, 0.0f,
         halfSize, y, -halfSize,   uvScale,  0.0f,    0.0f,  1.0f, 0.0f, 0.92f, 0.0f,
        -halfSize, y, -halfSize,   0.0f,     0.0f,    0.0f,  1.0f, 0.0f, 0.92f, 0.0f
    };

    glGenVertexArrays(1, &cloudVAO);
    glGenBuffers(1, &cloudVBO);
    glBindVertexArray(cloudVAO);
    glBindBuffer(GL_ARRAY_BUFFER, cloudVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vtx), vtx, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)0); glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(3 * sizeof(float))); glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(5 * sizeof(float))); glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(8 * sizeof(float))); glEnableVertexAttribArray(3);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(9 * sizeof(float))); glEnableVertexAttribArray(4);
    glBindVertexArray(0);

    glGenVertexArrays(1, &rainVAO);
    glGenBuffers(1, &rainVBO);
}

void initCelestialBodies() {
    sunTexture = loadUITexture("textures/environment/sun.png");
    moonPhasesTexture = loadUITexture("textures/environment/moon_phases.png");

    glGenVertexArrays(1, &celestialVAO);
    glGenBuffers(1, &celestialVBO);
    glBindVertexArray(celestialVAO);
    glBindBuffer(GL_ARRAY_BUFFER, celestialVBO);
    glBufferData(GL_ARRAY_BUFFER, 6 * 10 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)0); glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(3 * sizeof(float))); glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(5 * sizeof(float))); glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(8 * sizeof(float))); glEnableVertexAttribArray(3);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(9 * sizeof(float))); glEnableVertexAttribArray(4);
    glBindVertexArray(0);
}


const char* skyGlowVertexShaderSrc = R"(#version 330 core
layout (location = 0) in vec3 aDirection;

uniform mat4 view;
uniform mat4 projection;
uniform vec3 u_cameraPos;
uniform float u_pointSize;

void main() {
    vec3 dir = normalize(aDirection);
    vec3 worldPos = u_cameraPos + dir * 700.0;
    gl_Position = projection * view * vec4(worldPos, 1.0);
    gl_PointSize = u_pointSize;
}
)";

const char* skyGlowFragmentShaderSrc = R"(#version 330 core
uniform vec3 u_glowColor;
uniform float u_alpha;

out vec4 FragColor;

void main() {
    vec2 centered = gl_PointCoord - vec2(0.5);
    vec2 stretched = vec2(centered.x * 0.80, centered.y * 1.80);
    float dist = length(stretched);
    if (dist > 0.5 || u_alpha <= 0.002) discard;

    float core = 1.0 - smoothstep(0.00, 0.16, dist);
    float halo = 1.0 - smoothstep(0.08, 0.50, dist);
    float alpha = u_alpha * (core * 0.28 + halo * 0.72);
    FragColor = vec4(u_glowColor, alpha);
}
)";

void initSkyHorizonGlow() {
    unsigned int vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vs, 1, &skyGlowVertexShaderSrc, NULL); glCompileShader(vs); checkShaderErrors(vs, "sky glow vertex");
    glShaderSource(fs, 1, &skyGlowFragmentShaderSrc, NULL); glCompileShader(fs); checkShaderErrors(fs, "sky glow fragment");
    skyGlowProgram = glCreateProgram();
    glAttachShader(skyGlowProgram, vs);
    glAttachShader(skyGlowProgram, fs);
    glLinkProgram(skyGlowProgram); checkProgramErrors(skyGlowProgram);
    glDeleteShader(vs); glDeleteShader(fs);

    glGenVertexArrays(1, &skyGlowVAO);
    glGenBuffers(1, &skyGlowVBO);
    glBindVertexArray(skyGlowVAO);
    glBindBuffer(GL_ARRAY_BUFFER, skyGlowVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(glm::vec3), nullptr, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
}


const char* starVertexShaderSrc = R"(#version 330 core
layout (location = 0) in vec3 aDirection;
layout (location = 1) in float aBrightness;
layout (location = 2) in float aSize;
layout (location = 3) in float aTwinkle;

uniform mat4 view;
uniform mat4 projection;
uniform vec3 u_cameraPos;
uniform mat3 u_starRotation;
uniform float u_nightAlpha;

out float vAlpha;
out vec3 vColor;

void main() {
    vec3 dir = normalize(u_starRotation * aDirection);
    float horizonFade = smoothstep(0.015, 0.18, dir.y);
    float twinkle = 0.86 + 0.14 * aTwinkle;
    vAlpha = u_nightAlpha * horizonFade * aBrightness * twinkle;
    vColor = mix(vec3(0.76, 0.84, 1.0), vec3(1.0, 0.96, 0.84), aBrightness);

    vec3 worldPos = u_cameraPos + dir * 720.0;
    gl_Position = projection * view * vec4(worldPos, 1.0);
    gl_PointSize = aSize * (0.88 + 0.12 * aTwinkle);
}
)";

const char* starFragmentShaderSrc = R"(#version 330 core
in float vAlpha;
in vec3 vColor;
out vec4 FragColor;

void main() {
    vec2 centered = gl_PointCoord - vec2(0.5);
    float dist = length(centered);
    if (dist > 0.5 || vAlpha <= 0.002) discard;
    float softCircle = 1.0 - smoothstep(0.18, 0.5, dist);
    FragColor = vec4(vColor, vAlpha * softCircle);
}
)";

void initStarField() {
    starDistributionNoise.SetSeed(424242);
    starDistributionNoise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
    starDistributionNoise.SetFrequency(0.72f);
    starTwinkleNoise.SetSeed(919191);
    starTwinkleNoise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
    starTwinkleNoise.SetFrequency(0.55f);

    std::mt19937 rng(20260514u);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    // Keep a dense base layer so the night sky does not get large empty gaps,
    // then let Perlin noise add brighter clusters on top of it.
    constexpr int targetStars = 1800;
    constexpr int maxAttempts = targetStars * 28;
    starPoints.clear();
    starPoints.reserve(targetStars);

    for (int attempt = 0; attempt < maxAttempts && static_cast<int>(starPoints.size()) < targetStars; ++attempt) {
        const float z = unit(rng) * 2.0f - 1.0f;
        const float angle = unit(rng) * glm::two_pi<float>();
        const float radius = std::sqrt(std::max(0.0f, 1.0f - z * z));
        glm::vec3 dir(std::cos(angle) * radius, z, std::sin(angle) * radius);

        const float cloudiness = starDistributionNoise.GetNoise(dir.x * 3.1f + 17.0f,
                                                                dir.y * 3.1f - 9.0f,
                                                                dir.z * 3.1f + 4.0f);
        const float sparkle = starDistributionNoise.GetNoise(dir.x * 18.0f - 5.0f,
                                                             dir.y * 18.0f + 2.0f,
                                                             dir.z * 18.0f + 11.0f);
        const float density = cloudiness * 0.55f + sparkle * 0.25f + unit(rng) * 0.20f;
        const float baseStarChance = 0.18f;
        const bool inPerlinCluster = density > 0.12f + 0.08f * unit(rng);
        const bool inBackgroundLayer = unit(rng) < baseStarChance;
        if (!inPerlinCluster && !inBackgroundLayer) continue;

        StarPoint star;
        star.direction = glm::normalize(dir);
        const float clusterBoost = inPerlinCluster ? glm::clamp((density + 1.0f) * 0.28f, 0.0f, 0.42f) : 0.0f;
        star.brightness = glm::clamp(0.38f + clusterBoost + unit(rng) * 0.34f, 0.34f, 1.0f);
        star.size = glm::mix(1.15f, 3.1f, std::pow(star.brightness, 2.0f));
        star.twinkleSeed = unit(rng) * 1000.0f + static_cast<float>(attempt) * 0.137f;
        starPoints.push_back(star);
    }

    starVertexData.assign(starPoints.size() * 6, 0.0f);
    for (size_t i = 0; i < starPoints.size(); ++i) {
        starVertexData[i * 6 + 0] = starPoints[i].direction.x;
        starVertexData[i * 6 + 1] = starPoints[i].direction.y;
        starVertexData[i * 6 + 2] = starPoints[i].direction.z;
        starVertexData[i * 6 + 3] = starPoints[i].brightness;
        starVertexData[i * 6 + 4] = starPoints[i].size;
        starVertexData[i * 6 + 5] = 1.0f;
    }

    unsigned int vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vs, 1, &starVertexShaderSrc, NULL); glCompileShader(vs); checkShaderErrors(vs, "star vertex");
    glShaderSource(fs, 1, &starFragmentShaderSrc, NULL); glCompileShader(fs); checkShaderErrors(fs, "star fragment");
    starProgram = glCreateProgram();
    glAttachShader(starProgram, vs); glAttachShader(starProgram, fs);
    glLinkProgram(starProgram); checkProgramErrors(starProgram);
    glDeleteShader(vs); glDeleteShader(fs);

    glGenVertexArrays(1, &starVAO);
    glGenBuffers(1, &starVBO);
    glBindVertexArray(starVAO);
    glBindBuffer(GL_ARRAY_BUFFER, starVBO);
    glBufferData(GL_ARRAY_BUFFER, starVertexData.size() * sizeof(float), starVertexData.data(), GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0); glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float))); glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(4 * sizeof(float))); glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(5 * sizeof(float))); glEnableVertexAttribArray(3);
    glBindVertexArray(0);
}

void renderStars(float currentTime, const glm::vec3& sunDir, const glm::mat4& view, const glm::mat4& proj) {
    if (!starProgram || !starVAO || starPoints.empty()) return;

    float nightAlpha = 1.0f - glm::smoothstep(-0.24f, 0.04f, sunDir.y);
    if (isRaining) nightAlpha *= 0.18f;
    if (nightAlpha <= 0.002f) return;

    for (size_t i = 0; i < starPoints.size(); ++i) {
        const float twinkleNoise = starTwinkleNoise.GetNoise(starPoints[i].twinkleSeed,
                                                             currentTime * 0.18f,
                                                             starPoints[i].brightness * 8.0f);
        starVertexData[i * 6 + 5] = glm::clamp(twinkleNoise * 0.5f + 0.5f, 0.0f, 1.0f);
    }
    glBindBuffer(GL_ARRAY_BUFFER, starVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, starVertexData.size() * sizeof(float), starVertexData.data());

    const float angle = std::atan2(sunDir.y, sunDir.x) + glm::half_pi<float>();
    const float c = std::cos(angle), s = std::sin(angle);
    const glm::mat3 starRotation(
        c,  s, 0.0f,
       -s,  c, 0.0f,
        0.0f, 0.0f, 1.0f
    );

    GLboolean depthEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullEnabled = glIsEnabled(GL_CULL_FACE);
    GLboolean blendEnabled = glIsEnabled(GL_BLEND);
    GLboolean previousDepthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &previousDepthMask);

    if (depthEnabled) glDisable(GL_DEPTH_TEST);
    if (cullEnabled) glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glEnable(GL_PROGRAM_POINT_SIZE);

    glUseProgram(starProgram);
    glUniformMatrix4fv(glGetUniformLocation(starProgram, "view"), 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(glGetUniformLocation(starProgram, "projection"), 1, GL_FALSE, glm::value_ptr(proj));
    glUniform3fv(glGetUniformLocation(starProgram, "u_cameraPos"), 1, glm::value_ptr(renderCameraPos));
    glUniformMatrix3fv(glGetUniformLocation(starProgram, "u_starRotation"), 1, GL_FALSE, glm::value_ptr(starRotation));
    glUniform1f(glGetUniformLocation(starProgram, "u_nightAlpha"), nightAlpha);

    glBindVertexArray(starVAO);
    glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(starPoints.size()));
    glBindVertexArray(0);

    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (!blendEnabled) glDisable(GL_BLEND);
    glDepthMask(previousDepthMask);
    if (depthEnabled) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (cullEnabled) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
}

void renderSkyHorizonGlow(const glm::vec3& sunDir, const glm::mat4& view, const glm::mat4& proj) {
    if (!skyGlowProgram || !skyGlowVAO || !skyGlowVBO) return;

    glm::vec3 dir = sunDir;
    if (!std::isfinite(dir.x) || !std::isfinite(dir.y) || !std::isfinite(dir.z) || glm::length(dir) < 0.001f) return;
    dir = glm::normalize(dir);

    const float horizonGlow = 1.0f - glm::smoothstep(0.035f, 0.34f, std::abs(dir.y));
    if (horizonGlow <= 0.002f) return;

    const float aboveHorizon = glm::smoothstep(-0.10f, 0.13f, dir.y);
    const float twilight = (1.0f - glm::smoothstep(0.00f, 0.22f, std::abs(dir.y))) * (1.0f - aboveHorizon);
    const glm::vec3 sunriseColor(0.98f, 0.54f, 0.30f);
    const glm::vec3 sunsetColor(1.00f, 0.33f, 0.13f);
    const glm::vec3 violetColor(0.28f, 0.16f, 0.38f);
    glm::vec3 glowColor = glm::mix(sunsetColor, sunriseColor, glm::smoothstep(-0.25f, 0.25f, dir.x));
    glowColor = glm::mix(glowColor, violetColor, twilight * 0.42f);

    float alpha = horizonGlow * (0.40f + 0.42f * aboveHorizon);
    if (isRaining) alpha *= 0.28f;

    GLboolean depthEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullEnabled = glIsEnabled(GL_CULL_FACE);
    GLboolean blendEnabled = glIsEnabled(GL_BLEND);
    GLboolean previousDepthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &previousDepthMask);

    if (depthEnabled) glDisable(GL_DEPTH_TEST);
    if (cullEnabled) glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_PROGRAM_POINT_SIZE);

    glUseProgram(skyGlowProgram);
    glUniformMatrix4fv(glGetUniformLocation(skyGlowProgram, "view"), 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(glGetUniformLocation(skyGlowProgram, "projection"), 1, GL_FALSE, glm::value_ptr(proj));
    glUniform3fv(glGetUniformLocation(skyGlowProgram, "u_cameraPos"), 1, glm::value_ptr(renderCameraPos));
    glUniform3fv(glGetUniformLocation(skyGlowProgram, "u_glowColor"), 1, glm::value_ptr(glowColor));
    glUniform1f(glGetUniformLocation(skyGlowProgram, "u_alpha"), alpha);
    glUniform1f(glGetUniformLocation(skyGlowProgram, "u_pointSize"), 1100.0f);

    glBindVertexArray(skyGlowVAO);
    glBindBuffer(GL_ARRAY_BUFFER, skyGlowVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(glm::vec3), glm::value_ptr(dir));
    glDrawArrays(GL_POINTS, 0, 1);
    glBindVertexArray(0);

    glUseProgram(shaderProgram);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (!blendEnabled) glDisable(GL_BLEND);
    glDepthMask(previousDepthMask);
    if (depthEnabled) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (cullEnabled) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
}

void renderCelestialBillboard(const glm::vec3& direction, float size, unsigned int texture,
                              float u0, float v0, float u1, float v1) {
    if (!celestialVAO || !celestialVBO || !texture) return;

    glm::vec3 dir = direction;
    if (!std::isfinite(dir.x) || !std::isfinite(dir.y) || !std::isfinite(dir.z) || glm::length(dir) < 0.001f) return;
    dir = glm::normalize(dir);

    // Keep one billboard axis fixed in world space so the sun/moon texture does not roll
    // while it moves along the sky arc. The day/night direction is constrained to the X/Y
    // plane, so world Z is always perpendicular to it and keeps the quad centered overhead.
    const glm::vec3 right(0.0f, 0.0f, 1.0f);
    glm::vec3 up = glm::normalize(glm::cross(right, dir));

    const float distance = 640.0f;
    const glm::vec3 center = renderCameraPos + dir * distance;
    const glm::vec3 r = right * (size * 0.5f);
    const glm::vec3 u = up * (size * 0.5f);
    const glm::vec3 normal(0.0f, 1.0f, 0.0f);

    auto pushVertex = [](std::vector<float>& verts, const glm::vec3& pos, float uCoord, float vCoord, const glm::vec3& n) {
        verts.push_back(pos.x); verts.push_back(pos.y); verts.push_back(pos.z);
        verts.push_back(uCoord); verts.push_back(vCoord);
        verts.push_back(n.x); verts.push_back(n.y); verts.push_back(n.z);
        verts.push_back(1.0f); // full sky light: the sun/moon texture is not darkened by world lighting
        verts.push_back(0.0f);
    };

    std::vector<float> verts;
    verts.reserve(6 * 10);
    glm::vec3 a = center - r + u;
    glm::vec3 b = center + r + u;
    glm::vec3 c = center + r - u;
    glm::vec3 d = center - r - u;
    pushVertex(verts, a, u0, v0, normal);
    pushVertex(verts, b, u1, v0, normal);
    pushVertex(verts, c, u1, v1, normal);
    pushVertex(verts, c, u1, v1, normal);
    pushVertex(verts, d, u0, v1, normal);
    pushVertex(verts, a, u0, v0, normal);

    glBindTexture(GL_TEXTURE_2D, texture);
    glBindVertexArray(celestialVAO);
    glBindBuffer(GL_ARRAY_BUFFER, celestialVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, verts.size() * sizeof(float), verts.data());
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

void updateMoonPhaseForCycle(const glm::vec3& moonDir) {
    const bool moonBelowWorld = moonDir.y < -0.02f;
    if (moonBelowWorld && !moonWasBelowWorld) {
        currentMoonPhase = (currentMoonPhase + 1) % 8;
    }
    moonWasBelowWorld = moonBelowWorld;
}

void renderCelestialBodies(float currentTime, const glm::vec3& sunDir) {
    (void)currentTime;
    glUniform1i(u_useBiomeTint_location, 0);
    if (!celestialVAO || (!sunTexture && !moonPhasesTexture)) return;

    glm::vec3 moonDir = -sunDir;
    updateMoonPhaseForCycle(moonDir);

    GLboolean depthEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cullEnabled = glIsEnabled(GL_CULL_FACE);
    GLboolean blendEnabled = glIsEnabled(GL_BLEND);
    GLboolean previousDepthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &previousDepthMask);

    if (depthEnabled) glDisable(GL_DEPTH_TEST);
    if (cullEnabled) glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    // Minecraft-style sun/moon textures often keep a black RGB background instead of alpha.
    // Additive blending makes that black background invisible while preserving RGBA textures too.
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);

    glUniformMatrix4fv(u_modelLoc, 1, GL_FALSE, glm::value_ptr(glm::mat4(1.0f)));
    glUniform1i(u_isWater_location, 0);
    glUniform1i(u_isRain_location, 0);
    glUniform1i(u_useBiomeTint_location, 0);
    glUniform1f(u_sunIntensity_location, 1.0f);
    glUniform1f(u_ambientBase_location, 1.0f);
    glActiveTexture(GL_TEXTURE0);

    renderCelestialBillboard(sunDir, 128.8f, sunTexture, 0.0f, 0.0f, 1.0f, 1.0f);

    const int phase = std::clamp(currentMoonPhase, 0, 7);
    const int col = phase % 4;
    const int row = phase / 4;
    const float u0 = col * 0.25f;
    const float v0 = row * 0.5f;
    const float u1 = u0 + 0.25f;
    const float v1 = v0 + 0.5f;
    renderCelestialBillboard(moonDir, 100.8f, moonPhasesTexture, u0, v0, u1, v1);

    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (!blendEnabled) glDisable(GL_BLEND);
    glDepthMask(previousDepthMask);
    if (depthEnabled) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (cullEnabled) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
}

void renderCloudLayer(float currentTime) {
    if (!cloudVAO || !cloudTexture) return;
    glUniform1i(u_useBiomeTint_location, 0);
    const float cloudSpeed = 0.45f;
    glm::mat4 cloudModel = glm::translate(glm::mat4(1.0f), glm::vec3(currentTime * cloudSpeed, 0.0f, 0.0f));
    glUniformMatrix4fv(u_modelLoc, 1, GL_FALSE, glm::value_ptr(cloudModel));
    glUniform1i(u_isWater_location, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, cloudTexture);
    glBindVertexArray(cloudVAO);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, 12);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
    glUniformMatrix4fv(u_modelLoc, 1, GL_FALSE, glm::value_ptr(glm::mat4(1.0f)));
}

void renderRainLayer(float currentTime) {
    if (!isRaining || !rainTexture || !rainVAO || !rainVBO) return;
    glUniform1i(u_useBiomeTint_location, 0);

    const float rainRadius = 30.0f;
    const float gridSize = 1.0f;
    const float dropWidth = 0.032f;
    const float dropLength = 1.0f;
    const float rainTopOffset = rainRadius;
    const float rainBottomOffset = -rainRadius;
    const float fallSpeed = 15.0f;
    const float windX = 0.18f;
    const float windZ = -0.09f;

    glm::vec3 playerRainCenter = cameraPos;
    if (!std::isfinite(playerRainCenter.x) || !std::isfinite(playerRainCenter.y) || !std::isfinite(playerRainCenter.z)) {
        playerRainCenter = renderCameraPos;
    } else {
        playerRainCenter.y = cameraPos.y - EYE_HEIGHT + PLAYER_HEIGHT * 0.5f;
    }

    glm::vec3 rainAnchorPos = playerRainCenter;
    if (cameraMode == CameraMode::ThirdPersonBack &&
        std::isfinite(renderCameraPos.x) && std::isfinite(renderCameraPos.y) && std::isfinite(renderCameraPos.z)) {
        // В третьем лице видимый центр дождя воспринимается между камерой и игроком.
        // Поэтому не привязываем объём полностью ни к вынесенной камере, ни к модели:
        // середина отрезка удерживает игрока внутри центральной плотной зоны, а не на её краю.
        rainAnchorPos.x = (playerRainCenter.x + renderCameraPos.x) * 0.5f;
        rainAnchorPos.z = (playerRainCenter.z + renderCameraPos.z) * 0.5f;
    }

    // Центрируем область без округления к мировой сетке, чтобы радиус дождя не прыгал
    // и не выталкивал игрока к краю при дробных координатах.
    const float baseX = rainAnchorPos.x;
    const float baseZ = rainAnchorPos.z;
    const int cellRadius = static_cast<int>(std::ceil(rainRadius / gridSize));

    std::vector<float> v;
    v.reserve(4096 * 6 * 10);

    const float rainTop = rainAnchorPos.y + rainTopOffset;
    const float rainBottom = rainAnchorPos.y + rainBottomOffset;
    const float heightRange = std::max(1.0f, rainTop - rainBottom);

    auto appendDropQuad = [&](const glm::vec3& center, float length, float width, float alpha) {
        glm::vec3 halfX(width * 0.5f, 0.0f, 0.0f);
        glm::vec3 top(0.0f, length * 0.5f, 0.0f);
        glm::vec3 bottom(0.0f, -length * 0.5f, 0.0f);
        glm::vec3 a = center - halfX + top;
        glm::vec3 b = center + halfX + top;
        glm::vec3 c = center + halfX + bottom;
        glm::vec3 d = center - halfX + bottom;
        float quad[] = {
            a.x,a.y,a.z,0,0,0,0,1,1,alpha, b.x,b.y,b.z,1,0,0,0,1,1,alpha, c.x,c.y,c.z,1,1,0,0,1,1,alpha,
            c.x,c.y,c.z,1,1,0,0,1,1,alpha, d.x,d.y,d.z,0,1,0,0,1,1,alpha, a.x,a.y,a.z,0,0,0,0,1,1,alpha
        };
        v.insert(v.end(), std::begin(quad), std::end(quad));
    };

    for (int gx = -cellRadius; gx <= cellRadius; ++gx) {
        for (int gz = -cellRadius; gz <= cellRadius; ++gz) {
            float worldX = baseX + gx * gridSize;
            float worldZ = baseZ + gz * gridSize;
            float dx = worldX - rainAnchorPos.x;
            float dz = worldZ - rainAnchorPos.z;
            if ((dx * dx + dz * dz) > (rainRadius * rainRadius)) continue;

            float playerDx = worldX - playerRainCenter.x;
            float playerDz = worldZ - playerRainCenter.z;
            float playerDist2 = playerDx * playerDx + playerDz * playerDz;

            const int ix = static_cast<int>(std::floor(worldX));
            const int iz = static_cast<int>(std::floor(worldZ));
            uint32_t h = static_cast<uint32_t>((ix * 73856093) ^ (iz * 19349663));
            bool forceInnerRain = playerDist2 < 100.0f; // Гарантируем дождь в зоне игрока (~10 блоков).
            float densityBias = 68.0f;
            if (playerDist2 < 64.0f) densityBias = 92.0f; // Гуще в радиусе ~8 блоков от игрока.
            if (!forceInnerRain && (h % 100) > densityBias) continue;

            int dropCount = (playerDist2 < 16.0f) ? 2 : 1; // Доп. капля совсем рядом с игроком.
            for (int i = 0; i < dropCount; ++i) {
                uint32_t hi = h ^ static_cast<uint32_t>(i * 0x9e3779b9u);
                float jitterX = ((hi & 0x3FF) / 1023.0f - 0.5f) * gridSize;
                float jitterZ = (((hi >> 10) & 0x3FF) / 1023.0f - 0.5f) * gridSize;
                float phase = ((hi >> 20) & 0xFFF) / 4095.0f;
                float baseFall = std::fmod(currentTime * fallSpeed + phase * heightRange, heightRange);

                float width = dropWidth + (((hi >> 5) & 0xFF) / 255.0f) * 0.018f;
                float length = dropLength + (((hi >> 13) & 0xFF) / 255.0f) * 0.55f;
                float alpha = 0.34f + (((hi >> 23) & 0xFF) / 255.0f) * 0.20f;

                const int streamCount = 4;
                const float streamSpacing = heightRange / static_cast<float>(streamCount);
                for (int stream = 0; stream < streamCount; ++stream) {
                    float layeredFall = std::fmod(baseFall + stream * streamSpacing, heightRange);
                    float fallProgress = layeredFall / heightRange;
                    float y = rainTop - layeredFall;

                    glm::vec3 center(worldX + jitterX, y, worldZ + jitterZ);
                    // Компенсируем среднее смещение ветра: капли всё ещё наклоняются по падению,
                    // но вся область дождя остаётся визуально центрированной вокруг игрока.
                    center.x += windX * (fallProgress - 0.5f);
                    center.z += windZ * (fallProgress - 0.5f);

                    if (center.y + length * 0.5f < rainBottom) continue;
                    appendDropQuad(center, length, width, alpha);
                }
            }
        }
    }

    glBindVertexArray(rainVAO);
    glBindBuffer(GL_ARRAY_BUFFER, rainVBO);
    glBufferData(GL_ARRAY_BUFFER, v.size()*sizeof(float), v.data(), GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 10*sizeof(float), (void*)0); glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 10*sizeof(float), (void*)(3*sizeof(float))); glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 10*sizeof(float), (void*)(5*sizeof(float))); glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 10*sizeof(float), (void*)(8*sizeof(float))); glEnableVertexAttribArray(3);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 10*sizeof(float), (void*)(9*sizeof(float))); glEnableVertexAttribArray(4);

    glUniform1i(u_isRain_location, 1);
    glBindTexture(GL_TEXTURE_2D, rainTexture);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(v.size()/10));
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glUniform1i(u_isRain_location, 0);
    glBindVertexArray(0);
}

void updatePauseMenu(GLFWwindow* window) {
    static bool escWasPressed = false;
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
        if (!escWasPressed) {
            gamePaused = false;
            currentState = GameState::IN_GAME;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            glfwGetCursorPos(window, &lastX, &lastY);
            firstMouse = true;
        }
        escWasPressed = true;
    } else {
        escWasPressed = false;
    }
}

void handleMainMenuOptionsClick(GLFWwindow* window, int button) {
    if (button != GLFW_MOUSE_BUTTON_LEFT) return;

    double mx, my;
    glfwGetCursorPos(window, &mx, &my);

    if (isMouseOverButton(optionsDoneButton, mx, my)) {
        soundManager.playUISound("ui");
        currentState = GameState::MAIN_MENU;
        return;
    }

    for (int i = 0; i < OPTIONS_ROW1_BUTTON_COUNT; ++i) {
        if (isMouseOverButton(optionsRow1Buttons[i], mx, my)) {
            if (std::string(optionsRow1Buttons[i].label) == "Language...") {
                soundManager.playUISound("ui");
                refreshLanguageMenuEntries();
                currentState = GameState::LANGUAGE_MENU;
            }
            return;
        }
    }
}

void renderPauseMenu(int screenW, int screenH) {
    GLboolean depthWasEnabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean blendWasEnabled = glIsEnabled(GL_BLEND);
    GLboolean cullWasEnabled = glIsEnabled(GL_CULL_FACE);
    GLint prevBlendSrc, prevBlendDst;
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &prevBlendSrc);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &prevBlendDst);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glUseProgram(dimShaderProgram);
    glUniform4f(glGetUniformLocation(dimShaderProgram, "uColor"), 0.0f, 0.0f, 0.0f, 0.5f);
    glBindVertexArray(dimVAO);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);

    glUseProgram(uiShaderProgram);
    glm::mat4 proj = glm::ortho(0.0f, (float)screenW, (float)screenH, 0.0f);
    glUniformMatrix4fv(glGetUniformLocation(uiShaderProgram, "projection"), 1, GL_FALSE, glm::value_ptr(proj));
    glUniform1i(glGetUniformLocation(uiShaderProgram, "uUseTexture"), 1);
    glUniform4f(glGetUniformLocation(uiShaderProgram, "uColor"), 1.0f, 1.0f, 1.0f, 1.0f);
    glBindVertexArray(uiVAO);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(uiShaderProgram, "uTexture"), 0);

    // Кнопка Resume
    unsigned int texResume = menuButtonTexture;
    const bool resumeHovered = isMouseOverButton(pauseResumeButton, mouseX, mouseY);
    if (menuButtonHighlightTexture && resumeHovered) {
        texResume = menuButtonHighlightTexture;
    }
    glm::mat4 modelResume = glm::translate(glm::mat4(1.0f), glm::vec3(pauseResumeButton.absX, pauseResumeButton.absY, 0.0f));
    modelResume = glm::scale(modelResume, glm::vec3(pauseResumeButton.absW, pauseResumeButton.absH, 1.0f));
    glUniformMatrix4fv(glGetUniformLocation(uiShaderProgram, "model"), 1, GL_FALSE, glm::value_ptr(modelResume));
    glBindTexture(GL_TEXTURE_2D, texResume);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
    drawMinecraftTextCentered(
        pauseResumeButton.label,
        pauseResumeButton.absX + pauseResumeButton.absW * 0.5f,
        pauseResumeButton.absY + pauseResumeButton.absH * 0.52f,
        fitMinecraftButtonTextScale(pauseResumeButton.label, pauseResumeButton.absW, pauseResumeButton.absH),
        screenW,
        screenH,
        getMenuTextColor(resumeHovered)
    );

    // Кнопка Exit to Menu
    unsigned int texExit = menuButtonTexture;
    const bool exitHovered = isMouseOverButton(pauseExitButton, mouseX, mouseY);
    if (menuButtonHighlightTexture && exitHovered) {
        texExit = menuButtonHighlightTexture;
    }
    glm::mat4 modelExit = glm::translate(glm::mat4(1.0f), glm::vec3(pauseExitButton.absX, pauseExitButton.absY, 0.0f));
    modelExit = glm::scale(modelExit, glm::vec3(pauseExitButton.absW, pauseExitButton.absH, 1.0f));
    glUniformMatrix4fv(glGetUniformLocation(uiShaderProgram, "model"), 1, GL_FALSE, glm::value_ptr(modelExit));
    glBindTexture(GL_TEXTURE_2D, texExit);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
    drawMinecraftTextCentered(
        pauseExitButton.label,
        pauseExitButton.absX + pauseExitButton.absW * 0.5f,
        pauseExitButton.absY + pauseExitButton.absH * 0.52f,
        fitMinecraftButtonTextScale(pauseExitButton.label, pauseExitButton.absW, pauseExitButton.absH),
        screenW,
        screenH,
        getMenuTextColor(exitHovered)
    );

    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    if (blendWasEnabled) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    glBlendFunc(prevBlendSrc, prevBlendDst);
    if (cullWasEnabled) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    if (depthWasEnabled) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
}

void handlePauseMenuClick(GLFWwindow* window, int button) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        int w, h;
        glfwGetWindowSize(window, &w, &h);
        double mx, my;
        glfwGetCursorPos(window, &mx, &my);
        if (mx >= pauseResumeButton.absX && mx <= pauseResumeButton.absX + pauseResumeButton.absW &&
            my >= pauseResumeButton.absY && my <= pauseResumeButton.absY + pauseResumeButton.absH) {
            soundManager.playUISound("ui");
            gamePaused = false;
            currentState = GameState::IN_GAME;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            glfwGetCursorPos(window, &lastX, &lastY);
            firstMouse = true;
        } else if (mx >= pauseExitButton.absX && mx <= pauseExitButton.absX + pauseExitButton.absW &&
                   my >= pauseExitButton.absY && my <= pauseExitButton.absY + pauseExitButton.absH) {
            soundManager.playUISound("ui");
            exitToMenu(window, currentScreenW, currentScreenH);
        }
    }
}

// ----------------------------------------------------------------------
// Коллбэки GLFW
// ----------------------------------------------------------------------
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods) {
    if (currentState == GameState::MAIN_MENU) {
        if (action != GLFW_PRESS) return;
        handleMainMenuClick(window, button);
    } else if (currentState == GameState::WORLD_SELECT_MENU) {
        if (action != GLFW_PRESS) return;
        handleWorldSelectMenuClick(window, button);
    } else if (currentState == GameState::DELETE_WORLD_CONFIRM_MENU) {
        if (action != GLFW_PRESS) return;
        handleDeleteWorldConfirmMenuClick(window, button);
    }else if (currentState == GameState::MAIN_MENU_OPTIONS) {
        if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
            double mx, my;
            glfwGetCursorPos(window, &mx, &my);
            for (auto& slider : optionsSliders) {
                if (handleSliderClick(slider, mx, my)) return;
            }
        } else if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_RELEASE) {
            for (auto& slider : optionsSliders) releaseSlider(slider);
        }
        if (action == GLFW_PRESS) handleMainMenuOptionsClick(window, button);
    } else if (currentState == GameState::PAUSE_MENU) {
        if (action != GLFW_PRESS) return;
        handlePauseMenuClick(window, button);
    }else if (currentState == GameState::CREATIVE_INVENTORY) {
        // Заглушка
        return;
    } else if (currentState == GameState::LANGUAGE_MENU) {
        if (action != GLFW_PRESS) return;
        handleLanguageMenuClick(window, button);
    } else if (currentState == GameState::IN_GAME) {
        if (action != GLFW_PRESS) return;
        if (!movementEnabled) return;
        glm::vec3 rayDir = gameplayRayDir;
        int hx, hy, hz, face;
        if (rayCast(gameplayRayOrigin, rayDir, hx, hy, hz, face, 10.0f)) {
            if (button == GLFW_MOUSE_BUTTON_LEFT) {
                int blockType = getBlockAt(hx, hy, hz);
                if (blockType == 5) return;
                setBlockAt(hx, hy, hz, 0);
                soundManager.play(blockType, "hit", gameStarted);
            } else if (button == GLFW_MOUSE_BUTTON_RIGHT) {
                int nx = hx, ny = hy, nz = hz;
                switch (face) {
                    case 0: nx = hx + 1; break;
                    case 1: nx = hx - 1; break;
                    case 2: ny = hy + 1; break;
                    case 3: ny = hy - 1; break;
                    case 4: nz = hz + 1; break;
                    case 5: nz = hz - 1; break;
                }
                if (getBlockAt(nx, ny, nz) != 0 && getBlockAt(nx, ny, nz) != 5) return;
                setBlockAt(nx, ny, nz, currentBlockType);
                soundManager.play(currentBlockType, "place", gameStarted);
            }
        }
    }
}

void scroll_callback(GLFWwindow* window, double xoffset, double yoffset) {
    if (currentState == GameState::CREATIVE_INVENTORY) {
        inventoryScrollRow = std::max(0, inventoryScrollRow - static_cast<int>(yoffset));
        return;
    }
    
    if (currentState == GameState::WORLD_SELECT_MENU &&
        isInsideRect(static_cast<float>(mouseX), static_cast<float>(mouseY), worldListState.x, worldListState.y, worldListState.w, worldListState.h)) {
        scrollMenuList(worldListState, worldMenuEntries, yoffset);
    } else if (currentState == GameState::LANGUAGE_MENU &&
               isInsideRect(static_cast<float>(mouseX), static_cast<float>(mouseY), languageListState.x, languageListState.y, languageListState.w, languageListState.h)) {
        scrollMenuList(languageListState, languageMenuEntries, yoffset);
    }
}

void cursor_pos_callback(GLFWwindow* window, double x, double y) {
    mouseX = x;
    mouseY = y;
    if (currentState == GameState::MAIN_MENU_OPTIONS) {
        for (auto& slider : optionsSliders) {
            handleSliderDrag(slider, x, y);
        }
    }
    if (currentState != GameState::IN_GAME || gamePaused) return;
    if (firstMouse) {
        lastX = x;
        lastY = y;
        firstMouse = false;
    }
    float xoff = x - lastX;
    float yoff = lastY - y;
    lastX = x;
    lastY = y;
    xoff *= 0.1f;
    yoff *= 0.1f;
    yaw += xoff;
    pitch += yoff;
    if (pitch > 89.0f) pitch = 89.0f;
    if (pitch < -89.0f) pitch = -89.0f;
    glm::vec3 front;
    front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    front.y = sin(glm::radians(pitch));
    front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    cameraFront = glm::normalize(front);
}

// ----------------------------------------------------------------------
// Шейдеры и инициализация
// ----------------------------------------------------------------------
const char *vertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aTexCoord;
layout (location = 2) in vec3 aNormal;
layout (location = 3) in float aLight;
layout (location = 4) in float aBlockLight;
layout (location = 5) in vec3 aBiomeTint;
out vec2 TexCoord; out vec3 FragPos; out vec3 Normal; out float LightLevel; out float BlockLightLevel; out vec3 BiomeTint;
uniform mat4 model; uniform mat4 view; uniform mat4 projection; uniform int u_useBiomeTint; uniform vec3 u_guiBiomeTint;
void main() {
    vec4 worldPos = model * vec4(aPos, 1.0);
    gl_Position = projection * view * worldPos;
    TexCoord = aTexCoord; FragPos = worldPos.xyz;
    Normal = mat3(transpose(inverse(model))) * aNormal;
    LightLevel = aLight;
    BlockLightLevel = aBlockLight;
    if (u_useBiomeTint == 1) {
        BiomeTint = aBiomeTint;
    } else if (u_useBiomeTint == 2) {
        BiomeTint = mix(vec3(1.0), u_guiBiomeTint, aBiomeTint);
    } else {
        BiomeTint = vec3(1.0);
    }
}
)";
const char *fragmentShaderSource = R"(
#version 330 core
in vec2 TexCoord; out vec4 FragColor;
uniform sampler2D ourTexture; uniform float u_time; uniform int u_isWater; uniform int u_isRain;
uniform vec3 u_sunDir; uniform float u_sunIntensity; uniform float u_ambientBase;
in vec3 FragPos; in vec3 Normal; in float LightLevel; in float BlockLightLevel; in vec3 BiomeTint;
void main() {
    vec2 uv = TexCoord;
    if (u_isWater == 1) {
        float frames = 32.0, speed = 0.7;
        float frame = fract(u_time * speed) * frames;
        uv.y = uv.y / frames + floor(frame) / frames;
    }
    vec4 color = texture(ourTexture, uv);
    color.rgb *= BiomeTint;
    if (u_isWater==1) {
        float depthFactor = clamp(BlockLightLevel, 0.0, 1.0);
        vec3 shallowTint = vec3(0.28, 0.52, 0.72);
        vec3 deepTint = vec3(0.005, 0.055, 0.12);
        float depthFog = pow(depthFactor, 0.42);
        color.rgb = mix(color.rgb * shallowTint, deepTint, depthFog);
        color.a = mix(0.66, 0.985, depthFog);
    }
    if (u_isRain != 1 && color.a < 0.08) discard;
    if (u_isRain==1) {
        float rainMask = max(color.r, max(color.g, color.b));
        float sourceAlpha = (color.a > 0.01) ? color.a : rainMask;
        float rainAlpha = pow(clamp(sourceAlpha, 0.0, 1.0), 1.15) * 0.62;
        if (rainAlpha < 0.035) discard;
        vec3 rainTint = vec3(0.78, 0.80, 0.82);
        color = vec4(rainTint, rainAlpha);
    }
    vec3 n = normalize(Normal);
    float vertexLight = clamp(LightLevel, 0.0, 1.0);
    float blockLightOnly = (u_isWater == 1) ? 0.0 : clamp(BlockLightLevel, 0.0, 1.0);

    // Minecraft-подобное постоянное затенение граней: без "солнца сбоку".
    float faceShade = 0.80;
    if (n.y > 0.5) faceShade = 1.0;
    else if (n.y < -0.5) faceShade = 0.50;
    else if (abs(n.x) > 0.5) faceShade = 0.60;

    float ambientFactor = mix(0.10, 1.0, pow(vertexLight, 1.15));
    float dayFactor = mix(0.55, 1.0, clamp(u_sunIntensity, 0.0, 1.0));
    float sunLighting = u_ambientBase * ambientFactor * faceShade * dayFactor;

    // Блочный свет (факелы/лампы) не должен полностью гаснуть ночью.
    // Оставляем мягкую кривую, чтобы в темноте источники света выглядели ярко,
    // а днём не пересвечивали поверхность.
    float emissiveLighting = pow(blockLightOnly, 1.35) * 0.95;
    float lighting = max(sunLighting, emissiveLighting);

    if (u_isWater==1) lighting = max(lighting, mix(0.16, 0.045, pow(clamp(BlockLightLevel, 0.0, 1.0), 0.42)));
    FragColor = vec4(color.rgb * lighting, color.a);
}
)";
const char *reticleVertexSource = R"(#version 330 core
void main() { gl_PointSize = 10.0; gl_Position = vec4(0.0, 0.0, 0.0, 1.0); }
)";
const char *reticleFragmentSource = R"(#version 330 core
out vec4 FragColor;
void main() { vec2 c = gl_PointCoord; if (length(c-0.5)>0.4) discard; FragColor=vec4(1.0); }
)";
void checkShaderErrors(unsigned int s, const std::string& t) { int ok; glGetShaderiv(s,GL_COMPILE_STATUS,&ok); if(!ok){char l[512]; glGetShaderInfoLog(s,512,NULL,l); std::cerr<<t<<" error:\n"<<l<<std::endl;}}
void checkProgramErrors(unsigned int p) { int ok; glGetProgramiv(p,GL_LINK_STATUS,&ok); if(!ok){char l[512]; glGetProgramInfoLog(p,512,NULL,l); std::cerr<<"Link error:\n"<<l<<std::endl;}}
void evaluateDayNightCycle(float t, glm::vec3& sunDir, float& sunInt, float& amb, glm::vec3& sky) {
    float cycle = fmod(t, FULL_CYCLE_SECONDS) / FULL_CYCLE_SECONDS;
    float angle = cycle * glm::two_pi<float>() - glm::half_pi<float>();
    // Vertical east/west sky arc: no constant Z offset, so the sun and moon pass
    // directly over the world instead of sliding along the side of the sky.
    sunDir = glm::normalize(glm::vec3(cos(angle), sin(angle), 0.0f));
    // Keep daylight strong until the sun is actually near/below the horizon;
    // otherwise sunset gets dark while the sun is still visibly above ground.
    float daylight = glm::smoothstep(-0.18f, 0.22f, sunDir.y);
    sunInt = 0.05f + daylight * 0.95f;
    amb = 0.02f + daylight * 0.36f;

    const glm::vec3 nightSky(0.01f, 0.015f, 0.045f);
    const glm::vec3 daySky(0.53f, 0.81f, 0.92f);
    sky = glm::mix(nightSky, daySky, daylight);

    // Keep the clear color mostly neutral. Dawn/dusk warmth is rendered later
    // as a localized glow around the sun, so the moon side of the sky stays calm.
    float horizonGlow = 1.0f - glm::smoothstep(0.04f, 0.36f, std::abs(sunDir.y));
    float aboveHorizon = glm::smoothstep(-0.10f, 0.12f, sunDir.y);
    float warmthBoost = horizonGlow * (0.25f + 0.20f * aboveHorizon);
    sunInt = glm::clamp(sunInt + warmthBoost * 0.08f, 0.05f, 1.0f);
    amb = glm::clamp(amb + warmthBoost * 0.025f, 0.02f, 0.40f);
}
void initReticle() {
    unsigned int vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vs,1,&reticleVertexSource,NULL); glCompileShader(vs);
    glShaderSource(fs,1,&reticleFragmentSource,NULL); glCompileShader(fs);
    reticleProgram = glCreateProgram(); glAttachShader(reticleProgram,vs); glAttachShader(reticleProgram,fs);
    glLinkProgram(reticleProgram); checkProgramErrors(reticleProgram);
    glDeleteShader(vs); glDeleteShader(fs); glGenVertexArrays(1,&reticleVAO); glBindVertexArray(reticleVAO); glBindVertexArray(0);
}

// ----------------------------------------------------------------------
// main
// ----------------------------------------------------------------------
int main() {
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_ALPHA_BITS,8);
    GLFWmonitor* mon = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = glfwGetVideoMode(mon);
    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(mode->width, mode->height, "Voxel Builder", NULL, NULL);
    if (!window) { glfwTerminate(); return -1; }
    glfwSetWindowPos(window,0,0);
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, [](GLFWwindow*,int w,int h){ glViewport(0,0,w,h); });
    glfwSetCursorPosCallback(window, cursor_pos_callback);
    glfwSetMouseButtonCallback(window, mouse_button_callback);
    glfwSetScrollCallback(window, scroll_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    glfwSetWindowCloseCallback(window, [](GLFWwindow*){ if(gameStarted) saveAllChunks(); });

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) return -1;
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW); glEnable(GL_DEPTH_TEST);

    unsigned int vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vs,1,&vertexShaderSource,NULL); glCompileShader(vs); checkShaderErrors(vs,"vertex");
    glShaderSource(fs,1,&fragmentShaderSource,NULL); glCompileShader(fs); checkShaderErrors(fs,"fragment");
    shaderProgram = glCreateProgram(); glAttachShader(shaderProgram,vs); glAttachShader(shaderProgram,fs);
    glLinkProgram(shaderProgram); checkProgramErrors(shaderProgram);
    glDeleteShader(vs); glDeleteShader(fs); glUseProgram(shaderProgram);
    glUniform1i(glGetUniformLocation(shaderProgram,"ourTexture"),0);
    u_time_location = glGetUniformLocation(shaderProgram,"u_time");
    u_isWater_location = glGetUniformLocation(shaderProgram,"u_isWater");
    u_isRain_location = glGetUniformLocation(shaderProgram,"u_isRain");
    u_sunDir_location = glGetUniformLocation(shaderProgram,"u_sunDir");
    u_sunIntensity_location = glGetUniformLocation(shaderProgram,"u_sunIntensity");
    u_ambientBase_location = glGetUniformLocation(shaderProgram,"u_ambientBase");
    u_useBiomeTint_location = glGetUniformLocation(shaderProgram,"u_useBiomeTint");
    u_guiBiomeTint_location = glGetUniformLocation(shaderProgram,"u_guiBiomeTint");
    glUniform1i(u_useBiomeTint_location, 0);
    glUniform3f(u_guiBiomeTint_location, 1.0f, 1.0f, 1.0f);
    u_modelLoc = glGetUniformLocation(shaderProgram,"model");
    u_viewLoc = glGetUniformLocation(shaderProgram,"view");
    u_projLoc = glGetUniformLocation(shaderProgram,"projection");

    if (!loadBlockConfig("blocks.json")) return -1;
    if (!loadItemConfig("items.json")) return -1;
    initBiomeColorAssets();
    initUI(); loadMenuTextures(); loadHUDTextures(); initLanguageMenu();
    loadSliderTextures();
    initFOVSlider(optionsSliders);
    initCloudLayer();
    initCelestialBodies();
    initSkyHorizonGlow();
    initStarField();
    initPlayerRenderer();
    if (fs::exists("sounds/hurtflesh1.ogg")) {
        soundManager.loadPlayerSound("hurt", "sounds/hurtflesh1.ogg");
    }
    if (fs::exists("sounds/hurtflesh2.ogg")) {
        soundManager.loadPlayerSound("hurt", "sounds/hurtflesh2.ogg");
    }
    if (fs::exists("sounds/ui/click.ogg")) {
        soundManager.loadPlayerSound("ui", "sounds/ui/click.ogg");
    }
    unsigned int dimVS = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(dimVS, 1, &dimVertexShaderSrc, NULL); glCompileShader(dimVS);
    unsigned int dimFS = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(dimFS, 1, &dimFragmentShaderSrc, NULL); glCompileShader(dimFS);
    dimShaderProgram = glCreateProgram();
    glAttachShader(dimShaderProgram, dimVS);
    glAttachShader(dimShaderProgram, dimFS);
    glLinkProgram(dimShaderProgram);
    glDeleteShader(dimVS);
    glDeleteShader(dimFS);

    int screenW = mode->width, screenH = mode->height;
    currentScreenW = screenW; currentScreenH = screenH;
    updateButtonPositions(screenW, screenH);
    updatePhotoPosition(screenW, screenH);
    scanMusicFolder();
    scanAmbientSounds();
    currentState = GameState::MAIN_MENU;

    // Переменные для отслеживания нажатий клавиш
    static bool escWasPressedInMenu = false;
    
    while (!glfwWindowShouldClose(window)) {
        float now = glfwGetTime();
        if (currentState != GameState::PAUSE_MENU) {
            deltaTime = now - lastFrame;
            lastFrame = now;
        } else {
            deltaTime = 0.0f;
        }
        if (deltaTime > 0.1f) deltaTime = 0.1f;

        glfwPollEvents();

        // Обработка Escape в меню выбора мира
        if (currentState == GameState::WORLD_SELECT_MENU) {
            if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
                if (!escWasPressedInMenu) {
                    worldListState.selectedIndex = -1;
                    worldListState.lastClickedIndex = -1;
                }
                escWasPressedInMenu = true;
            } else {
                escWasPressedInMenu = false;
            }
        }

        // Обработка Escape в меню языка
        if (currentState == GameState::LANGUAGE_MENU) {
            if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
                if (!escWasPressedInMenu) {
                    currentState = GameState::MAIN_MENU;
                }
                escWasPressedInMenu = true;
            } else {
                escWasPressedInMenu = false;
            }
        }

        switch (currentState) {
            case GameState::MAIN_MENU:
                updateMainMenu(window);
                renderMainMenu(screenW, screenH);
                break;
            case GameState::WORLD_SELECT_MENU:
                updateWorldSelectMenu(window);
                renderWorldSelectMenu(screenW, screenH);
                break;
            case GameState::LANGUAGE_MENU:
                renderLanguageMenu(screenW, screenH);
                break;
            case GameState::DELETE_WORLD_CONFIRM_MENU:
                renderDeleteWorldConfirmMenu(screenW, screenH);
                break;
            case GameState::LOADING_GAME:
            case GameState::IN_GAME:
            case GameState::CREATIVE_INVENTORY:
                updateGame(window, deltaTime);
                renderGame(screenW, screenH, now);
                if (currentState == GameState::PAUSE_MENU)
                    break;
                break;
            case GameState::MAIN_MENU_OPTIONS:
                updateMainMenuOptions(window);
                renderMainMenuOptions(screenW, screenH);
                break;
            case GameState::PAUSE_MENU:
                renderGame(screenW, screenH, now);
                renderPauseMenu(screenW, screenH);
                updatePauseMenu(window);
                break;
        }

        glfwSwapBuffers(window);
    }

    if (gameStarted) {
        saveAllChunks();
        workerRunning = false;
        if (workerThread.joinable()) workerThread.join();
    }
    stopMusic();
        // Очистка ambient звука при выходе
    if (ambientSound) {
        delete ambientSound;
        ambientSound = nullptr;
    }
    glDeleteTextures(1, &menuBackgroundTexture);
    glDeleteTextures(1, &menuBackgroundLightTexture);
    glDeleteTextures(1, &menuBackgroundDarkTexture);
    glDeleteTextures(1, &menuButtonTexture);
    glDeleteTextures(1, &menuButtonHighlightTexture);
    glDeleteTextures(1, &menuPhotoTexture);
    glDeleteTextures(1, &menuButtonDisabledTexture);
    glDeleteTextures(1, &hotbarTexture);
    glDeleteTextures(1, &heartFullTexture);
    glDeleteTextures(1, &heartHalfTexture);
    glDeleteTextures(1, &hotbarSelTexture);
    glDeleteTextures(1, &heartContTexture);
    glDeleteTextures(1, &foodFullTexture);
    glDeleteTextures(1, &foodHalfTexture);
    glDeleteTextures(1, &foodEmptyTexture);
    glDeleteTextures(1, &inventoryTexture);
    glDeleteTextures(1, &inventoryScrollerTexture);
    glDeleteTextures(1, &inventoryScrollerDisabledTexture);
    glDeleteTextures(1, &minecraftAsciiTexture);
    for (auto& page : minecraftFontPages) {
        if (page.second != 0) {
            glDeleteTextures(1, &page.second);
        }
    }
    glDeleteVertexArrays(1, &uiVAO);
    glDeleteVertexArrays(1, &fontVAO);
    glDeleteBuffers(1, &uiVBO);
    glDeleteBuffers(1, &uiEBO);
    glDeleteBuffers(1, &fontVBO);
    glDeleteBuffers(1, &fontEBO);
    glDeleteProgram(uiShaderProgram);
    glDeleteVertexArrays(1, &dimVAO);
    glDeleteProgram(dimShaderProgram);
    for (auto& p : blockTypes) glDeleteTextures(1, &p.second.textureID);
    for (auto& p : itemTypes) {
        if (!p.second.isBlock && p.second.textureID != 0) {
            glDeleteTextures(1, &p.second.textureID);
        }
    }
    if (cloudTexture) glDeleteTextures(1, &cloudTexture);
    if (cloudVAO) glDeleteVertexArrays(1, &cloudVAO);
    if (cloudVBO) glDeleteBuffers(1, &cloudVBO);
    if (rainTexture) glDeleteTextures(1, &rainTexture);
    if (sunTexture) glDeleteTextures(1, &sunTexture);
    if (moonPhasesTexture) glDeleteTextures(1, &moonPhasesTexture);
    if (skyGlowVBO) glDeleteBuffers(1, &skyGlowVBO);
    if (skyGlowVAO) glDeleteVertexArrays(1, &skyGlowVAO);
    if (skyGlowProgram) glDeleteProgram(skyGlowProgram);
    if (starVBO) glDeleteBuffers(1, &starVBO);
    if (starVAO) glDeleteVertexArrays(1, &starVAO);
    if (starProgram) glDeleteProgram(starProgram);
    if (grassSideOverlayTexture) glDeleteTextures(1, &grassSideOverlayTexture);
    if (rainVAO) glDeleteVertexArrays(1, &rainVAO);
    if (rainVBO) glDeleteBuffers(1, &rainVBO);
    if (celestialVAO) glDeleteVertexArrays(1, &celestialVAO);
    if (celestialVBO) glDeleteBuffers(1, &celestialVBO);
    glDeleteProgram(shaderProgram);
    glDeleteVertexArrays(1, &reticleVAO);
    glDeleteProgram(reticleProgram);
    glfwTerminate();
    return 0;
}
