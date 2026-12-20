// Золотая погоня — раннер на C++ (Win32 + GDI, без внешних зависимостей)
// Сборка: g++ -O2 -std=c++17 -municode -mwindows main.cpp -o ..\GoldenChase.exe -lwinmm -lmsimg32 -lgdi32 -luser32

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "stats_io.h"

static const float PI_F = 3.14159265f;
static const float GRAVITY = 0.62f;
static const float JUMP_V = 12.6f;

/* ---------- состояние ---------- */

struct Boy {
  float x = 120;
  float jumpY = 0; /* высота над землёй */
  float vy = 0;
  float phase = 0;
  float invuln = 0;
  bool onGround = true;
};

struct Coin {
  float x = 0;
  float h = 0;
  float rot = 0;
  bool bar = false;
  bool gem = false;
};

struct Rock {
  float x = 0;
  float w = 0;
  float h = 0;      /* верхняя граница над землёй */
  float bottom = 0; /* нижняя граница над землёй (для летающих) */
  int type = 0;     /* 0 — камень, 1 — летающий (пригнуться), 2 — валун */
  bool gold = false;     /* золотая летучая мышь: бонус вместо урона */
  bool squeaked = false; /* писк уже прозвучал */
};

struct Particle {
  float x = 0, y = 0, vx = 0, vy = 0, life = 1, r = 1;
  COLORREF c = 0;
};

struct Drop {
  float x = 0, y = 0, vy = 0;
};

struct Pickup {
  float x = 0;
  float h = 0;
  float rot = 0;
  int type = 0; /* 0 — щит, 1 — магнит, 2 — ×2 золото */
};

struct Star {
  float x = 0, y = 0, r = 1, p = 0;
};

HWND g_hwnd = nullptr;
int W = 1280;
int H = 720;
HDC g_memDC = nullptr;
HBITMAP g_memBmp = nullptr;

Boy boy;
std::vector<Coin> coins;
std::vector<Rock> rocks;
std::vector<Pickup> pickups;
std::vector<Particle> parts;
std::vector<Drop> drops;
struct Meteor {
  float x = 0, y = 0, vx = 0, vy = 0;
  bool warned = false;
};
std::vector<Meteor> meteors;
float meteorTimer = 1500;
std::vector<Star> stars;

int score = 0;
int lives = 3;
int state = 0; /* 0 — старт, 1 — игра, 2 — конец, 3 — настройки */
int best = 0;
float t = 0;
float worldSpeed = 6;
float skill = 0.15f;
float difficulty = 0.15f;
float coinTimer = 40;
float rockTimer = 90;
float g_boulderWarn = 0; /* секунды до появления катящегося валуна (красный «!») */
float duneOffset = 0;
float duneOffset2 = 0;
float groundOffset = 0;

/* счётчик пройденной дистанции в метрах (40 px = 1 м) */
int g_meters = 0;
std::vector<int> g_runSamples; /* золото по секундам забега для мини-графика */
int g_sampleTimer = 0;
float g_distAcc = 0;

bool g_downHeld = false;
bool g_padDown = false; /* присед с геймпада */
int g_mouseX = -1;
int g_mouseY = -1;
int g_pressFlash = 0; /* кадры анимации нажатия кнопки */
int g_lastNewCount = -1; /* сколько новых доступных покупок было в прошлом кадре */
void Rumble(WORD strength, int ms);
void CoinBurst();
void SpawnConfetti();
void AfterPurchase(int before, const std::wstring& label = L"");
int AffordableAllTotal();

/* комбо, эффекты урона и подбираемые бонусы */
int g_combo = 0;
float g_comboTimer = 0;
int g_bestComboRun = 0;
float g_hurtFlash = 0;
COLORREF g_flashColor = RGB(220, 30, 30); /* цвет вспышки: красный при уроне, золотой при бонусе */
float g_shake = 0;
float g_magnetTimer = 0;
float g_goldX2 = 0;
float g_timeWarp = 0; /* замедление мира */
float g_featherTime = 0; /* временный двойной прыжок */
float g_pickupTimer = 700;
float g_dropTimer = 120;
int g_fogGold = 0; /* золото, собранное в туман за забег */
int g_gemsRun = 0; /* самоцветы за забег */
int g_gemStreak = 0; /* самоцветы подряд */
int g_gemBonuses = 0; /* сколько раз получен бонус серии за забег */

/* питомец-компаньон */
float g_petX = 60;
float g_petY = 120;
int g_petChain = 0; /* серия монет, подобранных питомцем */
int g_petBonusKind = 0; /* 0 золото, 1 магнит, 2 звезда */
float g_petGoldTime = 0; /* золотой питомец: двойные монеты */
float g_petGuard = 0;    /* перезарядка защиты питомца */

/* босс-секция: гигантский валун */
bool g_boss = false;
float g_bossTime = 0;
float g_bossGap = 0;
int g_nextBoss = 1200;
int g_bossKills = 0; /* сколько босс-секций пережито за забег */

bool IsDucking() {
  return (g_downHeld || g_padDown) && state == 1 && boy.onGround;
}

/* ---------- магазин и бонусы ---------- */

struct ShopItem {
  const wchar_t* name;
  const wchar_t* sub;
  int price;
};

const ShopItem g_items[7] = {
    {L"Двойной прыжок", L"Баночка с газировкой", 50},
    {L"Щит", L"Мыльный пузырь", 100},
    {L"Магнит", L"Скрепка-переросток", 50},
    {L"Реактивное ускорение", L"Порошок", 25},
    {L"Смягчение", L"Подушка", 75},
    {L"Сердце +1", L"Постоянное улучшение", 750},
    {L"Магнит навсегда", L"Постоянное улучшение", 1000},
};

int g_stock[5] = {0, 0, 0, 0, 0};
int g_permHeart = 0;  /* постоянные улучшения (gold_runner_permanent.txt) */
int g_permMagnet = 0;
int g_petOwned = 0; /* птица-компаньон куплена */
int g_petMagnetLvl = 0; /* уровень радиуса магнита питомца (0..3) */
int g_petSkin = 0;     /* цвет птицы (0..2) */
int g_wallet = 0;
int g_shopSel = 0;
int g_shopSelByPage[3] = {0, 0, 0};
RECT g_shopRows[7] = {};
std::vector<Particle> g_shopParts; /* золотые искры при покупке в магазине */
RECT g_shopTabRects[3] = {};
int g_achScroll = 0; /* прокрутка экрана достижений */
RECT g_shopBtn = {0, 0, 0, 0};
RECT g_recordsBtn = {0, 0, 0, 0};
RECT g_resetBtn = {0, 0, 0, 0};
RECT g_resetYes = {0, 0, 0, 0};
RECT g_resetNo = {0, 0, 0, 0};
bool g_confirmReset = false;
float g_recordsAnim = 0; /* анимация появления медалей */
RECT g_buyAllBtn = {0, 0, 0, 0};
int g_confirmBuy = -1; /* предмет, ожидающий подтверждения */
RECT g_confirmYes = {0, 0, 0, 0};
RECT g_confirmNo = {0, 0, 0, 0};
struct FloatLabel {
  float x = 0, y = 0, life = 1;
  std::wstring text;
};
std::vector<FloatLabel> g_floatLabels; /* всплывающие «−N» над строкой */
std::vector<std::wstring> g_purchaseLog; /* история покупок за сессию */

/* бонусы текущего забега */
bool g_doubleJump = false;
bool g_magnet = false;
int g_jumpsLeft = 1;
bool g_shield = false;
bool g_pillow = false;
float g_boost = 0;
float g_slow = 0;

/* ---------- кэши GDI ---------- */

std::map<COLORREF, HBRUSH> g_brushCache;
std::map<unsigned long long, HPEN> g_penCache;
std::map<int, HFONT> g_fontCache;

HBRUSH GetBrush(COLORREF c) {
  auto it = g_brushCache.find(c);
  if (it != g_brushCache.end()) return it->second;
  HBRUSH b = CreateSolidBrush(c);
  g_brushCache[c] = b;
  return b;
}

HPEN GetPen(COLORREF c, int width, bool roundCap) {
  unsigned long long key =
      ((unsigned long long)c << 16) | ((unsigned long long)width << 1) | (roundCap ? 1ull : 0ull);
  auto it = g_penCache.find(key);
  if (it != g_penCache.end()) return it->second;
  HPEN p;
  if (roundCap) {
    LOGBRUSH lb = {BS_SOLID, c, 0};
    p = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND, width, &lb, 0, nullptr);
  } else {
    p = CreatePen(PS_SOLID, width, c);
  }
  g_penCache[key] = p;
  return p;
}

HFONT GetFont(int size, bool bold) {
  int key = size * 2 + (bold ? 1 : 0);
  auto it = g_fontCache.find(key);
  if (it != g_fontCache.end()) return it->second;
  HFONT f = CreateFontW(-size, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
  g_fontCache[key] = f;
  return f;
}

/* ---------- мелкие помощники ---------- */

static std::mt19937 g_rng(std::random_device{}());

float Rand01() {
  std::uniform_real_distribution<float> d(0.0f, 1.0f);
  return d(g_rng);
}

COLORREF Blend(COLORREF a, COLORREF b, float f) {
  f = std::clamp(f, 0.0f, 1.0f);
  int r = (int)(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * f);
  int g = (int)(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * f);
  int bl = (int)(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * f);
  return RGB(r, g, bl);
}

std::wstring WStr(const std::wstring& s) { return s; }

std::wstring Format1(float v) {
  wchar_t buf[32];
  swprintf(buf, 32, L"%.1f", v);
  return std::wstring(buf);
}

float GroundY() { return H - std::max(64.0f, H * 0.12f); }

std::wstring ExeDir() {
  wchar_t buf[MAX_PATH];
  DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
  std::wstring s(buf, n);
  size_t p = s.find_last_of(L"\\/");
  return p == std::wstring::npos ? std::wstring(L".") : s.substr(0, p);
}

/* ---------- рисование ---------- */

void FillRectC(HDC dc, float x, float y, float w, float h, COLORREF c) {
  RECT r = {(LONG)x, (LONG)y, (LONG)(x + w), (LONG)(y + h)};
  ::FillRect(dc, &r, GetBrush(c));
}

void FillRectAlpha(HDC dc, int x, int y, int w, int h, COLORREF c, float alpha) {
  static HDC srcDC = nullptr;
  static HBITMAP srcBmp = nullptr;
  static COLORREF srcColor = 1;
  if (!srcDC) {
    srcDC = CreateCompatibleDC(dc);
    srcBmp = CreateCompatibleBitmap(dc, 1, 1);
    SelectObject(srcDC, srcBmp);
  }
  if (srcColor != c) {
    HBRUSH b = CreateSolidBrush(c);
    RECT r = {0, 0, 1, 1};
    FillRect(srcDC, &r, b);
    DeleteObject(b);
    srcColor = c;
  }
  BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)(std::clamp(alpha, 0.0f, 1.0f) * 255), 0};
  AlphaBlend(dc, x, y, w, h, srcDC, 0, 0, 1, 1, bf);
}

void FillEllipseC(HDC dc, float cx, float cy, float rx, float ry, COLORREF c) {
  HGDIOBJ oldBr = SelectObject(dc, GetBrush(c));
  HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  Ellipse(dc, (int)(cx - rx), (int)(cy - ry), (int)(cx + rx), (int)(cy + ry));
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);
}

void LineC(HDC dc, float x1, float y1, float x2, float y2, COLORREF c, int width = 1,
           bool roundCap = false) {
  HGDIOBJ old = SelectObject(dc, GetPen(c, width, roundCap));
  MoveToEx(dc, (int)x1, (int)y1, nullptr);
  LineTo(dc, (int)x2, (int)y2);
  SelectObject(dc, old);
}

void FillRoundRect(HDC dc, float x, float y, float w, float h, float r, COLORREF c) {
  HGDIOBJ oldBr = SelectObject(dc, GetBrush(c));
  HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  RoundRect(dc, (int)x, (int)y, (int)(x + w), (int)(y + h), (int)(r * 2), (int)(r * 2));
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);
}

void GradientRect(HDC dc, int x, int y, int w, int h, COLORREF top, COLORREF bottom) {
  if (w <= 0 || h <= 0) return;
  TRIVERTEX v[2];
  v[0].x = x;
  v[0].y = y;
  v[0].Red = (COLOR16)(GetRValue(top) << 8);
  v[0].Green = (COLOR16)(GetGValue(top) << 8);
  v[0].Blue = (COLOR16)(GetBValue(top) << 8);
  v[0].Alpha = 0;
  v[1].x = x + w;
  v[1].y = y + h;
  v[1].Red = (COLOR16)(GetRValue(bottom) << 8);
  v[1].Green = (COLOR16)(GetGValue(bottom) << 8);
  v[1].Blue = (COLOR16)(GetBValue(bottom) << 8);
  v[1].Alpha = 0;
  GRADIENT_RECT gr = {0, 1};
  GradientFill(dc, v, 2, &gr, 1, GRADIENT_FILL_RECT_V);
}

void DrawTextIn(HDC dc, const std::wstring& s, int x, int y, int w, int h, int size, bool bold,
                COLORREF color, UINT flags) {
  HGDIOBJ old = SelectObject(dc, GetFont(size, bold));
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, color);
  RECT r = {x, y, x + w, y + h};
  DrawTextW(dc, s.c_str(), (int)s.size(), &r, flags | DT_SINGLELINE);
  SelectObject(dc, old);
}

/* ---------- звук ---------- */

struct Sound {
  std::vector<short> pcm;
  int sampleRate = 22050;
};

Sound sJump, sCoin, sBar, sHit, sDeath, sCombo, sGem, sBat;
bool g_sndJumpFile = false, g_sndCoinFile = false, g_sndBarFile = false;
bool g_sndHitFile = false, g_sndDeathFile = false;

/* громкость 0..1 (сохраняется в gold_runner_volume.txt) */
float g_volume = 0.8f;
float g_lastVolume = 0.8f;
std::vector<char> g_playBuf;

/* зоны интерфейса для кликов */
RECT g_settingsBtn = {0, 0, 0, 0};
RECT g_backBtn = {0, 0, 0, 0};
RECT g_pauseContinue = {0, 0, 0, 0};
RECT g_pauseMenu = {0, 0, 0, 0};
RECT g_pauseRestart = {0, 0, 0, 0};
RECT g_pauseSettings = {0, 0, 0, 0};
int g_settingsReturn = 0; /* куда вернуться из настроек: 0 = меню, 5 = пауза */
RECT g_sliderRect = {0, 0, 0, 0};

/* менеджер звуков: не даём звукам накладываться и перебивать друг друга без нужды */
ULONGLONG g_soundEnd = 0;
int g_soundPriority = -1;
ULONGLONG g_lastCoinTick = 0;

bool BeginSound(int priority, int durationMs) {
  ULONGLONG now = GetTickCount64();
  if (now < g_soundEnd && priority <= g_soundPriority) return false;
  g_soundEnd = now + (ULONGLONG)durationMs;
  g_soundPriority = priority;
  return true;
}

bool InRect(const RECT& r, int x, int y) {
  return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

Sound MakeTone(float f0, float f1, float ms, int wave, float vol) {
  const int sr = 22050;
  int n = (int)(sr * ms / 1000.0f);
  Sound s;
  s.sampleRate = sr;
  s.pcm.resize((size_t)n);
  double phase = 0.0;
  for (int i = 0; i < n; i++) {
    float tt = (float)i / sr;
    float f = f0 + (f1 - f0) * (i / (float)n);
    phase += f / sr;
    float ph = (float)(phase - std::floor(phase));
    float v = 0;
    switch (wave) {
      case 0: v = sinf(ph * 2 * PI_F); break;
      case 1: v = ph < 0.5f ? 1.0f : -1.0f; break;
      case 2: v = 4 * fabsf(ph - 0.5f) - 1; break;
      default: v = 2 * ph - 1; break;
    }
    float env = expf(-3.5f * tt);
    s.pcm[(size_t)i] = (short)(v * env * vol * 32767);
  }

  return s;
}

bool LoadWav(const std::wstring& path, Sound& out) {
  std::ifstream f(std::filesystem::path(path), std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  std::streamoff size = f.tellg();
  f.seekg(0, std::ios::beg);
  if (size < 44) return false;
  std::vector<char> buf((size_t)size);
  if (!f.read(buf.data(), size)) return false;

  if (std::memcmp(buf.data(), "RIFF", 4) != 0 || std::memcmp(buf.data() + 8, "WAVE", 4) != 0) {
    return false;
  }

  size_t pos = 12;
  uint16_t channels = 1, bits = 16;
  uint32_t sr = 22050, dataSize = 0;
  const char* data = nullptr;
  while (pos + 8 <= buf.size()) {
    uint32_t sz = 0;
    std::memcpy(&sz, buf.data() + pos + 4, 4);
    size_t next = pos + 8 + (size_t)sz + (sz & 1u);
    if (std::memcmp(buf.data() + pos, "fmt ", 4) == 0 && pos + 24 <= buf.size()) {
      std::memcpy(&channels, buf.data() + pos + 10, 2);
      std::memcpy(&sr, buf.data() + pos + 12, 4);
      std::memcpy(&bits, buf.data() + pos + 22, 2);
    } else if (std::memcmp(buf.data() + pos, "data", 4) == 0) {
      data = buf.data() + pos + 8;
      dataSize = sz;
      if (pos + 8 + (size_t)sz > buf.size()) dataSize = (uint32_t)(buf.size() - pos - 8);
    }
    pos = next;
  }

  if (!data || bits != 16 || channels < 1 || dataSize < 2) return false;
  size_t frames = dataSize / (2 * channels);
  out.sampleRate = (int)sr;
  out.pcm.resize(frames);
  const short* src = reinterpret_cast<const short*>(data);
  for (size_t i = 0; i < frames; i++) out.pcm[i] = src[i * channels];
  return true;
}

void PlaySoundObj(const Sound& s) {
  if (s.pcm.empty() || g_volume <= 0.001f) return;
  PlaySoundW(nullptr, nullptr, 0); /* остановить предыдущий */

  size_t n = s.pcm.size();
  size_t dataBytes = n * 2;
  g_playBuf.resize(44 + dataBytes);
  auto put32 = [&](int off, unsigned int v) { std::memcpy(&g_playBuf[(size_t)off], &v, 4); };
  auto put16 = [&](int off, unsigned short v) { std::memcpy(&g_playBuf[(size_t)off], &v, 2); };
  std::memcpy(&g_playBuf[0], "RIFF", 4);
  put32(4, (unsigned int)(36 + dataBytes));
  std::memcpy(&g_playBuf[8], "WAVEfmt ", 8);
  put32(16, 16);
  put16(20, 1);
  put16(22, 1);
  put32(24, (unsigned int)s.sampleRate);
  put32(28, (unsigned int)(s.sampleRate * 2));
  put16(32, 2);
  put16(34, 16);
  std::memcpy(&g_playBuf[36], "data", 4);
  put32(40, (unsigned int)dataBytes);

  short* dst = reinterpret_cast<short*>(g_playBuf.data() + 44);
  for (size_t i = 0; i < n; i++) dst[i] = (short)(s.pcm[i] * g_volume);

  PlaySoundA((LPCSTR)g_playBuf.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

void LoadVolume() {
  int v = 80;
  std::ifstream in(std::filesystem::path(ExeDir() + L"\\gold_runner_volume.txt"));
  if (in >> v) v = std::clamp(v, 0, 100);
  g_volume = v / 100.0f;
  if (g_volume > 0.001f) g_lastVolume = g_volume;
}

void SaveVolume() {
  std::ofstream out(std::filesystem::path(ExeDir() + L"\\gold_runner_volume.txt"));
  out << (int)lroundf(g_volume * 100);
}

void ChangeVolume(float delta) {
  float v = std::clamp(g_volume + delta, 0.0f, 1.0f);
  v = floorf(v * 10 + 0.5f) / 10;
  if (v == g_volume) return;
  g_volume = v;
  SaveVolume();
  if (g_volume > 0.001f) {
    PlaySoundObj(sCoin);
  } else {
    PlaySoundW(nullptr, nullptr, 0);
  }
}

void ToggleMute() {
  if (g_volume > 0.001f) {
    g_lastVolume = g_volume;
    g_volume = 0;
    PlaySoundW(nullptr, nullptr, 0);
  } else {
    g_volume = g_lastVolume > 0.001f ? g_lastVolume : 0.8f;
    PlaySoundObj(sCoin);
  }
  SaveVolume();
}

void InitAudio() {
  sJump = MakeTone(520, 520, 80, 0, 0.45f);
  sCoin = MakeTone(700, 700, 100, 2, 0.5f);
  sBar = MakeTone(990, 990, 130, 2, 0.6f);
  sHit = MakeTone(160, 140, 200, 1, 0.55f);
  sDeath = MakeTone(330, 180, 800, 3, 0.65f);
  sCombo = MakeTone(1046, 1318, 140, 2, 0.55f);
  sGem = MakeTone(1320, 1760, 160, 0, 0.5f);
  sBat = MakeTone(2200, 2600, 60, 0, 0.3f);

  std::wstring dir = ExeDir() + L"\\assets\\";
  g_sndHitFile = LoadWav(dir + L"goldaaa.wav", sHit);
  g_sndDeathFile = LoadWav(dir + L"goldaaa_slow.wav", sDeath);
  g_sndCoinFile = LoadWav(dir + L"coin.wav", sCoin);
  g_sndBarFile = LoadWav(dir + L"bar.wav", sBar);
  g_sndJumpFile = LoadWav(dir + L"jump.wav", sJump);

  LoadVolume();
}

/* ---------- музыка (waveOut: не конфликтует с PlaySound-эффектами) ---------- */

const int MUSIC_RATE = 22050;
const int MUSIC_BUFFERS = 3;
const int MUSIC_SAMPLES = 6615; /* 0.3 с */
const double PI_D = 3.14159265358979323846;

HWAVEOUT g_musicOut = nullptr;
WAVEHDR g_musicHdr[MUSIC_BUFFERS] = {};
std::vector<short> g_musicBuf[MUSIC_BUFFERS];
bool g_musicReady = false;
bool g_musicPlaying = false;
float g_musicFade = 1.0f;
double g_musicTime = 0;
bool g_musicLayer2 = false;
bool g_musicLayer3 = false;
bool g_musicBoost = false; /* ускоренная музыка во время события */
bool g_musicAnticipation = false; /* нагнетание перед событием */
bool g_eventWarned = false;
int g_musicTone = 0; /* транспонирование музыки под событие */

const float g_chords[4] = {110.0f, 87.31f, 130.81f, 98.0f}; /* A, F, C, G */

void MusicFill(short* buf, int n) {
  for (int i = 0; i < n; i++) {
    double tt = g_musicTime;
    float root = g_chords[((int)(tt / 4.0)) % 4];
    root *= powf(2.0f, g_musicTone / 12.0f);

    /* слой 1: тёплый аккорд-подложка */
    float v = sinf((float)(2 * PI_D * root * tt)) * 0.16f +
              sinf((float)(2 * PI_D * root * 1.5 * tt)) * 0.10f;
    v *= 0.75f + 0.25f * sinf((float)(2 * PI_D * 0.5 * tt));

    /* слой 2: пульс баса со скоростью */
    if (g_musicLayer2) {
      double beat = fmod(tt, 0.5);
      float env = (float)exp(-beat * 8.0);
      v += sinf((float)(2 * PI_D * root * 0.5 * tt)) * 0.12f * env;
    }
    /* слой 3: арпеджио на высокой скорости */
    if (g_musicLayer3) {
      int step = (int)(tt / 0.25);
      float mult = step % 4 == 0 ? 2.0f : (step % 4 == 2 ? 3.0f : 2.5f);
      double st = fmod(tt, 0.25);
      float env = (float)exp(-st * 10.0);
      v += sinf((float)(2 * PI_D * root * mult * tt)) * 0.08f * env;
    }

    buf[i] = (short)(std::clamp(v, -1.0f, 1.0f) * g_volume * 0.8f * 32767);
    g_musicTime += 1.0 / MUSIC_RATE;
  }
}

void InitMusic() {
  WAVEFORMATEX wf = {};
  wf.wFormatTag = WAVE_FORMAT_PCM;
  wf.nChannels = 1;
  wf.nSamplesPerSec = MUSIC_RATE;
  wf.wBitsPerSample = 16;
  wf.nBlockAlign = 2;
  wf.nAvgBytesPerSec = MUSIC_RATE * 2;
  if (waveOutOpen(&g_musicOut, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
    g_musicOut = nullptr;
    return;
  }
  for (int i = 0; i < MUSIC_BUFFERS; i++) {
    g_musicBuf[i].resize(MUSIC_SAMPLES);
    WAVEHDR& h = g_musicHdr[i];
    h = {};
    h.lpData = (LPSTR)g_musicBuf[i].data();
    h.dwBufferLength = MUSIC_SAMPLES * 2;
    waveOutPrepareHeader(g_musicOut, &h, sizeof(WAVEHDR));
  }
  g_musicReady = true;
}

void MusicUpdate() {
  if (!g_musicReady) return;
  bool want = state == 1 && g_volume > 0.001f;
  float target = want ? 1.0f : 0.0f;
  /* плавное затухание/появление музыки (~0.25 с) */
  if (fabsf(g_musicFade - target) > 0.001f) {
    g_musicFade += std::clamp(target - g_musicFade, -1.0f / 15.0f, 1.0f / 15.0f);
    DWORD v = (DWORD)(std::clamp(g_musicFade, 0.0f, 1.0f) * 0xFFFF);
    waveOutSetVolume(g_musicOut, (v << 16) | v);
  }
  if (!want) {
    if (g_musicFade <= 0.001f && g_musicPlaying) {
      waveOutReset(g_musicOut);
      g_musicPlaying = false;
    }
    return;
  }
  g_musicLayer2 = worldSpeed > 8.0f || g_musicBoost || g_musicAnticipation;
  g_musicLayer3 = worldSpeed > 11.0f || g_musicBoost;
  if (!g_musicPlaying) {
    for (int i = 0; i < MUSIC_BUFFERS; i++) {
      MusicFill(g_musicBuf[i].data(), MUSIC_SAMPLES);
      g_musicHdr[i].dwFlags &= ~WHDR_DONE;
      waveOutWrite(g_musicOut, &g_musicHdr[i], sizeof(WAVEHDR));
    }
    g_musicPlaying = true;
    return;
  }
  for (int i = 0; i < MUSIC_BUFFERS; i++) {
    if (g_musicHdr[i].dwFlags & WHDR_DONE) {
      MusicFill(g_musicBuf[i].data(), MUSIC_SAMPLES);
      g_musicHdr[i].dwFlags &= ~WHDR_DONE;
      waveOutWrite(g_musicOut, &g_musicHdr[i], sizeof(WAVEHDR));
    }
  }
}

/* ---------- сохранение рекорда ---------- */

int bestMeters = 0;
bool g_recordPassed = false; /* рекорд по золоту побит в этом забеге */
bool g_comboRecordPassed = false;
float g_recordToast = 0; /* баннер «Новый рекорд!» */
int g_fanfare = 0; /* отложенная вторая нота фанфар */
std::vector<Particle> g_confetti; /* конфетти при новом рекорде */
bool g_medalSoundPlayed = false;
bool g_newBest = false;

/* накопительная статистика (хранится в gold_runner_save.txt) */
int g_statRuns = 0;
int g_statCoins = 0;
int g_statBestCombo = 0;
int g_bestGpm = 0;

int GoldPerMinute() {
  return t > 0 ? (int)lroundf(score * 3600.0f / t) : 0;
}

void LoadBest() {
  std::ifstream in(std::filesystem::path(ExeDir() + L"\\gold_runner_best.txt"));
  int v = 0;
  if (in >> v) best = v;
}

void SaveBest(int v) {
  std::ofstream out(std::filesystem::path(ExeDir() + L"\\gold_runner_best.txt"));
  out << v;
}

void LoadBestMeters() {
  std::ifstream in(std::filesystem::path(ExeDir() + L"\\gold_runner_best_meters.txt"));
  int v = 0;
  if (in >> v) bestMeters = v;
}

void SaveBestMeters(int v) {
  std::ofstream out(std::filesystem::path(ExeDir() + L"\\gold_runner_best_meters.txt"));
  out << v;
}

void LoadProgress() {
  std::ifstream in(std::filesystem::path(ExeDir() + L"\\gold_runner_save.txt"));
  int wallet = 0;
  if (in >> wallet) g_wallet = std::max(0, wallet);
  std::string tok;
  if (in >> tok) {
    bool oldBits = tok.size() == 5 && tok.find_first_not_of("01") == std::string::npos;
    if (oldBits) {
      /* старый формат «куплено/нет» -> по одному заряду */
      for (int i = 0; i < 5; i++) g_stock[i] = tok[(size_t)i] == '1' ? 1 : 0;
    } else {
      g_stock[0] = std::max(0, atoi(tok.c_str()));
      for (int i = 1; i < 5; i++) {
        int v = 0;
        if (in >> v) g_stock[i] = std::max(0, v);
      }
    }
  }

  /* необязательная статистика (старые файлы её не содержат) */
  RunStats st;
  LoadStats(in, st);
  g_statRuns = st.runs;
  g_statCoins = st.coins;
  g_statBestCombo = st.bestCombo;
  g_bestGpm = st.bestGpm;
}

void SaveProgress() {
  std::ofstream out(std::filesystem::path(ExeDir() + L"\\gold_runner_save.txt"));
  out << g_wallet << '\n';
  for (int i = 0; i < 5; i++) out << g_stock[i] << (i < 4 ? ' ' : '\n');
  RunStats st;
  st.runs = g_statRuns;
  st.coins = g_statCoins;
  st.bestCombo = g_statBestCombo;
  st.bestGpm = g_bestGpm;
  SaveStats(out, st);
}

void LoadPermanent() {
  int v = 0;
  std::ifstream in(std::filesystem::path(ExeDir() + L"\\gold_runner_permanent.txt"));
  if (in >> v) g_permHeart = std::clamp(v, 0, 3);
  if (in >> v) g_permMagnet = std::clamp(v, 0, 1);
  if (in >> v) g_petOwned = std::clamp(v, 0, 1);
  if (in >> v) g_petMagnetLvl = std::clamp(v, 0, 3);
  if (in >> v) g_petSkin = std::clamp(v, 0, 2);
}

void SavePermanent() {
  std::ofstream out(std::filesystem::path(ExeDir() + L"\\gold_runner_permanent.txt"));
  out << g_permHeart << ' ' << g_permMagnet << ' ' << g_petOwned << ' ' << g_petMagnetLvl << ' '
      << g_petSkin;
}

/* ---------- случайные события ---------- */

struct GameEvent {
  const wchar_t* name;
  const wchar_t* desc;
  float duration;  /* длительность в кадрах (60 кадров = 1 с) */
  float speedMul;  /* множитель темпа */
  float rockMul;   /* множитель интервала камней (0 — камней нет) */
  float coinMul;   /* множитель интервала монет */
  int rockMode;    /* -1: как обычно, 1: только птицы, 2: только валуны */
  float barChance; /* шанс слитка в группе монет */
  COLORREF color;  /* цвет баннера */
  int fx;          /* 0 — нет, 1 — песчаные полосы, 2 — пыль от земли */
  float gemChance = 0.05f; /* шанс самоцвета в группе монет */
  bool meteorRain = false; /* событие ускоряет падение золотых метеоров */
  bool musicBoost = false; /* событие ускоряет музыку */
};

const GameEvent g_events[] = {
    {L"Золотая лихорадка", L"Монеты так и сыплются!", 600, 1.10f, 2.00f, 0.40f, -1, 0.30f,
     RGB(255, 217, 74), 0, 0.05f, false, true},
    {L"Каменный дождь", L"Камни падают чаще!", 480, 1.00f, 0.40f, 1.50f, -1, 0.12f,
     RGB(210, 170, 130), 2},
    {L"Песчаная буря", L"Темп замедлен, пыль кругом", 480, 0.68f, 1.30f, 1.10f, -1, 0.12f,
     RGB(230, 200, 140), 1},
    {L"Попутный ветер", L"Беги быстрее!", 360, 1.35f, 1.50f, 0.90f, -1, 0.12f,
     RGB(140, 220, 255), 0},
    {L"Птичья стая", L"Пригибайся!", 480, 1.05f, 0.70f, 1.20f, 1, 0.12f, RGB(235, 130, 120), 0},
    {L"Оползень", L"Только валуны!", 420, 0.95f, 0.70f, 1.30f, 2, 0.12f, RGB(200, 180, 160), 2},
    {L"Затишье", L"Передышка: камней нет", 420, 0.75f, 0.00f, 0.80f, -1, 0.12f,
     RGB(160, 230, 170), 0},
    {L"Метеорный дождь", L"Метеоры и валуны летят со всех сторон!", 420, 1.05f, 0.45f, 1.30f, 2, 0.12f,
     RGB(255, 170, 120), 2, 0.05f, true},
    {L"Слитковый бум", L"Больше слитков!", 420, 1.00f, 1.30f, 0.80f, -1, 0.55f,
     RGB(255, 240, 160), 0},
    {L"Радужный час", L"Золото сыплется дождём!", 480, 1.15f, 1.20f, 0.35f, -1, 0.50f,
     RGB(255, 220, 140), 0},
    {L"Кристальный дождь", L"Самоцветы сыплются!", 420, 1.00f, 1.20f, 0.70f, -1, 0.12f,
     RGB(140, 230, 255), 0, 0.35f},
};

const int EVENT_COUNT = (int)(sizeof(g_events) / sizeof(g_events[0]));

int g_event = -1;
float g_eventTime = 0;
float g_eventCooldown = 600;
int g_lastEvent = -1;
bool g_fullAch = false; /* открыты все достижения */

bool EventActive() { return g_event >= 0 && g_eventTime > 0; }

void StartEvent() {
  int pool = g_fullAch ? EVENT_COUNT : EVENT_COUNT - 1;
  int id = std::min(pool - 1, (int)(Rand01() * pool));
  if (pool > 1 && id == g_lastEvent) id = (id + 1) % pool;
  g_event = id;
  g_eventTime = g_events[id].duration;
  g_lastEvent = id;
  g_eventWarned = false;
  if (BeginSound(3, 700)) PlaySoundObj(sBar);
}

void EndEvent() {
  g_event = -1;
  g_eventTime = 0;
  g_eventCooldown = 600 + Rand01() * 600;
}

/* ---------- биомы ---------- */

struct Biome {
  const wchar_t* name;
  COLORREF skyTop, skyMid, skyBottom;
  COLORREF dune1, dune2;
  COLORREF groundTop, groundBottom;
  COLORREF star;
};

const Biome g_biomes[] = {
    {L"Ночная пустыня", RGB(23, 13, 51), RGB(59, 33, 88), RGB(122, 61, 36), RGB(74, 42, 69),
     RGB(58, 32, 56), RGB(90, 52, 24), RGB(43, 23, 8), RGB(255, 233, 184)},
    {L"Закатный каньон", RGB(36, 14, 48), RGB(110, 38, 64), RGB(214, 108, 52), RGB(96, 40, 58),
     RGB(70, 28, 44), RGB(110, 50, 30), RGB(50, 18, 10), RGB(255, 200, 150)},
    {L"Оазис", RGB(8, 28, 42), RGB(20, 66, 72), RGB(120, 160, 110), RGB(30, 80, 66),
     RGB(22, 60, 50), RGB(70, 100, 50), RGB(30, 50, 20), RGB(200, 255, 220)},
    {L"Золотая шахта", RGB(30, 18, 10), RGB(70, 40, 18), RGB(150, 90, 30), RGB(90, 60, 30),
     RGB(70, 45, 22), RGB(110, 80, 40), RGB(40, 26, 10), RGB(255, 220, 140)},
    {L"Лунный лес", RGB(14, 18, 44), RGB(40, 48, 90), RGB(90, 100, 120), RGB(40, 52, 70),
     RGB(30, 40, 56), RGB(60, 70, 60), RGB(24, 30, 26), RGB(220, 240, 255)},
    {L"Ледяная ночь", RGB(10, 18, 40), RGB(30, 50, 90), RGB(120, 150, 180), RGB(40, 60, 90),
     RGB(28, 42, 66), RGB(70, 90, 110), RGB(20, 30, 44), RGB(220, 240, 255)},
    {L"Кристальная пещера", RGB(18, 10, 34), RGB(50, 24, 74), RGB(96, 40, 90), RGB(52, 36, 84),
     RGB(36, 24, 60), RGB(64, 44, 84), RGB(22, 12, 30), RGB(200, 255, 240)},
    {L"Радужная заря", RGB(40, 16, 60), RGB(120, 50, 90), RGB(240, 160, 90), RGB(110, 60, 120),
     RGB(80, 40, 90), RGB(120, 70, 100), RGB(40, 20, 40), RGB(255, 240, 200)},
};
const int BIOME_COUNT = (int)(sizeof(g_biomes) / sizeof(g_biomes[0]));
int g_biome = 0;
float g_biomeBanner = 0;
bool g_caveClean = false;   /* в пещере пока без урона */
bool g_caveCleared = false; /* пещера пройдена без урона */
int g_caveCleans = 0;       /* сколько сегментов пещеры пройдено без урона */

/* погода поверх биома */
const wchar_t* g_weatherNames[6] = {L"ясно",    L"звёздный дождь", L"туман",
                                    L"пыль",    L"снег",           L"кристальный блеск"};
int g_weather = 0;

/* ---------- сложность ---------- */

int g_preset = 1; /* 0 лёгкая, 1 обычная, 2 сложная, 3 ад */
const wchar_t* g_presetNames[4] = {L"Лёгкая", L"Обычная", L"Сложная", L"Ад"};
const float g_presetSkill[4] = {0.05f, 0.15f, 0.35f, 0.60f};

void LoadPreset() {
  int v = 1;
  std::ifstream in(std::filesystem::path(ExeDir() + L"\\gold_runner_difficulty.txt"));
  if (in >> v) g_preset = std::clamp(v, 0, 3);
}

void SavePreset() {
  std::ofstream out(std::filesystem::path(ExeDir() + L"\\gold_runner_difficulty.txt"));
  out << g_preset;
}

/* ---------- ежедневный забег ---------- */

bool g_daily = false;
int g_dailyBest = 0;
int g_dailyDate = 0;    /* YYYYMMDD дня лучшего результата */
int g_dailyClaimed = 0; /* выполненные миссии дня (биты) */
int g_streakDate = 0;   /* день последней засчитанной серии */
int g_streak = 0;       /* серия дней подряд */
int g_weekBest = 0;     /* лучший результат недели */
int g_weekKey = 0;      /* понедельник этой недели (YYYYMMDD) */
bool g_weekNew = false; /* недельный рекорд побит в этом забеге */
std::wstring g_missionToast;
float g_missionToastTime = 0;

int TodayStamp() {
  SYSTEMTIME st;
  GetLocalTime(&st);
  return st.wYear * 10000 + st.wMonth * 100 + st.wDay;
}

int YesterdayStamp() {
  SYSTEMTIME st;
  GetLocalTime(&st);
  FILETIME ft;
  SystemTimeToFileTime(&st, &ft);
  ULARGE_INTEGER u;
  u.LowPart = ft.dwLowDateTime;
  u.HighPart = ft.dwHighDateTime;
  u.QuadPart -= 864000000000ULL; /* минус сутки в 100-нс единицах */
  ft.dwLowDateTime = u.LowPart;
  ft.dwHighDateTime = u.HighPart;
  SYSTEMTIME y;
  FileTimeToSystemTime(&ft, &y);
  return y.wYear * 10000 + y.wMonth * 100 + y.wDay;
}

int MondayStamp() {
  SYSTEMTIME st;
  GetLocalTime(&st);
  int back = st.wDayOfWeek == 0 ? 6 : st.wDayOfWeek - 1;
  FILETIME ft;
  SystemTimeToFileTime(&st, &ft);
  ULARGE_INTEGER u;
  u.LowPart = ft.dwLowDateTime;
  u.HighPart = ft.dwHighDateTime;
  u.QuadPart -= (ULONGLONG)back * 864000000000ULL;
  ft.dwLowDateTime = u.LowPart;
  ft.dwHighDateTime = u.HighPart;
  SYSTEMTIME m;
  FileTimeToSystemTime(&ft, &m);
  return m.wYear * 10000 + m.wMonth * 100 + m.wDay;
}

void LoadWeekly() {
  g_weekKey = MondayStamp();
  g_weekBest = 0;
  std::ifstream in(std::filesystem::path(ExeDir() + L"\\gold_runner_weekly.txt"));
  int key = 0, best = 0;
  if (in >> key >> best && key == g_weekKey) g_weekBest = std::max(0, best);
}

void SaveWeekly() {
  std::ofstream out(std::filesystem::path(ExeDir() + L"\\gold_runner_weekly.txt"));
  out << g_weekKey << ' ' << g_weekBest;
}

int DailyGoldGoal() { return 50 + (TodayStamp() % 5) * 25; }
int DailyMetersGoal() { return 300 + (TodayStamp() % 4) * 100; }
int DailyComboGoal() { return 8 + TodayStamp() % 8; }

void LoadDaily() {
  std::ifstream in(std::filesystem::path(ExeDir() + L"\\gold_runner_daily.txt"));
  int date = 0, best = 0;
  if (!(in >> date >> best)) return;
  int claimed = 0, sdate = 0, streak = 0;
  if (in >> claimed) {
    if (in >> sdate >> streak) {
      g_streakDate = sdate;
      g_streak = std::max(0, streak);
    }
  }
  if (date == TodayStamp()) {
    g_dailyDate = date;
    g_dailyBest = std::max(0, best);
    g_dailyClaimed = claimed;
  }
}

void SaveDaily() {
  std::ofstream out(std::filesystem::path(ExeDir() + L"\\gold_runner_daily.txt"));
  out << g_dailyDate << ' ' << g_dailyBest << ' ' << g_dailyClaimed << ' ' << g_streakDate
      << ' ' << g_streak;
}

void CheckDailyMissions() {
  if (!g_daily || state != 1) return;
  bool done[3] = {score >= DailyGoldGoal(), g_meters >= DailyMetersGoal(),
                  g_bestComboRun >= DailyComboGoal()};
  bool changed = false;
  for (int i = 0; i < 3; i++) {
    if (done[i] && !(g_dailyClaimed & (1 << i))) {
      g_dailyClaimed |= 1 << i;
      g_wallet += 50;
      changed = true;
    }
  }
  if ((g_dailyClaimed & 7) == 7 && !(g_dailyClaimed & 8)) {
    /* бонус за все три миссии */
    g_dailyClaimed |= 8;
    g_wallet += 100;
    changed = true;
    g_missionToast = L"Все миссии дня выполнены! +100 золота";
    /* серия дней подряд */
    if (g_streakDate != TodayStamp()) {
      g_streak = (g_streakDate == YesterdayStamp()) ? g_streak + 1 : 1;
      g_streakDate = TodayStamp();
      int reward = std::min(200, 25 * g_streak);
      g_wallet += reward;
      g_missionToast = L"Серия дней " + std::to_wstring(g_streak) + L"! +" +
                       std::to_wstring(reward) + L" золота";
      if (g_streak % 7 == 0) {
        /* недельный бонус */
        g_wallet += 100;
        g_missionToast = L"Неделя подряд! +100 золота";
      }
    }
  } else if (changed) {
    g_missionToast = L"Миссия дня выполнена! +50 золота";
  }
  if (changed) {
    g_dailyDate = TodayStamp();
    SaveDaily();
    SaveProgress();
    g_missionToastTime = 180;
    if (BeginSound(3, 500)) PlaySoundObj(sBar);
  }
}

/* ---------- достижения ---------- */

struct Achievement {
  const wchar_t* name;
  const wchar_t* desc;
};

const Achievement g_achievements[] = {
    {L"Первое золото", L"Собрать 100 золота за забег"},
    {L"Комбо-мастер", L"Собрать комбо 16"},
    {L"Марафонец", L"Пробежать 500 м за забег"},
    {L"Коллекционер", L"Накопить 1000 золота всего"},
    {L"Легенда пустыни", L"Пробежать 1500 м за забег"},
    {L"Туманный охотник", L"Собрать 50 золота в тумане"},
    {L"Боссобойца", L"Пережить босс-секцию"},
    {L"Недельный герой", L"Серия 7 дней подряд"},
    {L"Кристальный коллекционер", L"Собрать 50 самоцветов за забег"},
    {L"Кристальный шторм", L"Три бонуса серии за забег"},
    {L"Пещерный ходок", L"Пройти Кристальную пещеру без урона"},
    {L"Пещерный мастер", L"Три чистых сегмента пещеры"},
    {L"Месячный герой", L"Серия 30 дней подряд"},
};
const int ACH_COUNT = (int)(sizeof(g_achievements) / sizeof(g_achievements[0]));

int g_achMask = 0;    /* какие уже открыты */
int g_achNew = 0;     /* очередь новых для уведомлений */
int g_achToastId = -1;
float g_achToastTime = 0;

void LoadAchievements() {
  int v = 0;
  std::ifstream in(std::filesystem::path(ExeDir() + L"\\gold_runner_achievements.txt"));
  if (in >> v) g_achMask = v;
}

void SaveAchievements() {
  std::ofstream out(std::filesystem::path(ExeDir() + L"\\gold_runner_achievements.txt"));
  out << g_achMask;
}

void Unlock(int id) {
  if (id < 0 || id >= ACH_COUNT) return;
  int bit = 1 << id;
  if (g_achMask & bit) return;
  g_achMask |= bit;
  g_achNew |= bit;
  SaveAchievements();
  Rumble(25000, 180);
}

void CheckAchievements() {
  if (score >= 100) Unlock(0);
  if (g_bestComboRun >= 16) Unlock(1);
  if (g_meters >= 500) Unlock(2);
  if (g_statCoins >= 1000) Unlock(3);
  if (g_meters >= 1500) Unlock(4);
  if (g_fogGold >= 50) Unlock(5);
  if (g_bossKills > 0) Unlock(6);
  if (g_streak >= 7) Unlock(7);
  if (g_gemsRun >= 50) Unlock(8);
  if (g_gemBonuses >= 3) Unlock(9);
  if (g_caveCleared) Unlock(10);
  if (g_caveCleans >= 3) Unlock(11);
  if (g_streak >= 30) Unlock(12);
}

int AchievementCount() {
  int n = 0;
  for (int i = 0; i < ACH_COUNT; i++) {
    if (g_achMask & (1 << i)) n++;
  }
  return n;
}

/* текущий прогресс достижения: значение и цель */
void AchProgress(int id, int& cur, int& goal) {
  switch (id) {
    case 0: cur = score; goal = 100; break;
    case 1: cur = g_bestComboRun; goal = 16; break;
    case 2: cur = g_meters; goal = 500; break;
    case 3: cur = g_statCoins; goal = 1000; break;
    case 4: cur = g_meters; goal = 1500; break;
    case 5: cur = g_fogGold; goal = 50; break;
    case 6: cur = g_bossKills; goal = 1; break;
    case 7: cur = g_streak; goal = 7; break;
    case 8: cur = g_gemsRun; goal = 50; break;
    case 9: cur = g_gemBonuses; goal = 3; break;
    case 10: cur = g_caveCleared ? 1 : 0; goal = 1; break;
    case 11: cur = g_caveCleans; goal = 3; break;
    default: cur = g_streak; goal = 30; break;
  }
}

/* ---------- скины ---------- */

struct Skin {
  const wchar_t* name;
  int price;
  COLORREF robe, accent, turban;
};

const Skin g_skins[] = {
    {L"Классика", 0, RGB(182, 68, 46), RGB(255, 217, 74), RGB(29, 92, 92)},
    {L"Ночной странник", 120, RGB(58, 74, 140), RGB(200, 215, 255), RGB(70, 50, 120)},
    {L"Золотой принц", 220, RGB(200, 150, 30), RGB(255, 240, 180), RGB(150, 40, 40)},
    {L"Изумрудный", 320, RGB(40, 130, 90), RGB(255, 217, 74), RGB(90, 60, 30)},
    {L"Радужный", 0, RGB(180, 70, 160), RGB(255, 240, 160), RGB(70, 130, 200)},
};
const int SKIN_COUNT = (int)(sizeof(g_skins) / sizeof(g_skins[0]));

int g_skinOwned = 1; /* битовая маска купленных; скин 0 есть всегда */
int g_skinSel = 0;
int g_shopPage = 0; /* 0 — предметы, 1 — скины */

void LoadSkins() {
  std::ifstream in(std::filesystem::path(ExeDir() + L"\\gold_runner_skins.txt"));
  int owned = 0, sel = 0;
  if (in >> owned >> sel) {
    g_skinOwned = owned | 1;
    g_skinSel = std::clamp(sel, 0, SKIN_COUNT - 1);
  }
  /* скрытый скин доступен только за полный набор достижений */
  if (g_skinSel == SKIN_COUNT - 1 && g_achMask != (1 << ACH_COUNT) - 1) g_skinSel = 0;
}

void SaveSkins() {
  std::ofstream out(std::filesystem::path(ExeDir() + L"\\gold_runner_skins.txt"));
  out << g_skinOwned << ' ' << g_skinSel;
}

/* ---------- режимы игры ---------- */

int g_mode = 0; /* 0 обычный, 1 испытание, 2 погоня */
const wchar_t* g_modeNames[4] = {L"Обычный", L"Испытание", L"Погоня", L"Легенда"};
float g_chaseGap = 520; /* отрыв преследователя в «Погоне», px */

void LoadMode() {
  int v = 0;
  std::ifstream in(std::filesystem::path(ExeDir() + L"\\gold_runner_mode.txt"));
  if (in >> v) g_mode = std::clamp(v, 0, 3);
  if (g_mode == 3 && g_achMask != (1 << ACH_COUNT) - 1) g_mode = 0;
}

void SaveMode() {
  std::ofstream out(std::filesystem::path(ExeDir() + L"\\gold_runner_mode.txt"));
  out << g_mode;
}

void LoadShopPage() {
  int v = 0;
  std::ifstream in(std::filesystem::path(ExeDir() + L"\\gold_runner_shoppage.txt"));
  if (in >> v) g_shopPage = std::clamp(v, 0, 2);
}

void SaveShopPage() {
  std::ofstream out(std::filesystem::path(ExeDir() + L"\\gold_runner_shoppage.txt"));
  out << g_shopPage;
}

/* переключение страницы магазина с памятью выбора на каждой */
void SetShopPage(int page) {
  g_confirmBuy = -1;
  g_shopSelByPage[g_shopPage] = g_shopSel;
  g_shopPage = std::clamp(page, 0, 2);
  int rows = g_shopPage == 0 ? 7 : (g_shopPage == 1 ? SKIN_COUNT : 3);
  g_shopSel = std::clamp(g_shopSelByPage[g_shopPage], 0, rows - 1);
  SaveShopPage();
  if (BeginSound(0, 80)) PlaySoundObj(sJump);
}

/* шаг по списку магазина: на границе списка звук другой */
void ShopStep(int dir) {
  int rows = g_shopPage == 0 ? 7 : (g_shopPage == 1 ? SKIN_COUNT : 3);
  bool atEnd = (dir > 0 && g_shopSel == rows - 1) || (dir < 0 && g_shopSel == 0);
  g_shopSel = ((g_shopSel + dir) % rows + rows) % rows;
  if (BeginSound(0, 60)) PlaySoundObj(atEnd ? sHit : sJump);
}

/* ---------- игровая логика ---------- */

void InitStars() {
  stars.clear();
  for (int i = 0; i < 90; i++) {
    Star s;
    s.x = Rand01();
    s.y = Rand01() * 0.72f;
    s.r = Rand01() * 1.5f + 0.4f;
    s.p = Rand01() * PI_F * 2;
    stars.push_back(s);
  }
}

void Reset() {
  if (g_daily) g_rng.seed((unsigned)TodayStamp()); /* одинаковый забег для всех в этот день */
  score = 0;
  lives = g_mode == 1 ? 1 : 3 + g_permHeart;
  coins.clear();
  rocks.clear();
  pickups.clear();
  drops.clear();
  meteors.clear();
  meteorTimer = 1500;
  parts.clear();
  coinTimer = 40;
  rockTimer = 90;
  g_boulderWarn = 0;
  t = 0;
  worldSpeed = 6;
  skill = g_presetSkill[g_preset];
  difficulty = skill;
  duneOffset = 0;
  duneOffset2 = 0;
  groundOffset = 0;
  g_meters = 0;
  g_recordPassed = false;
  g_comboRecordPassed = false;
  g_recordToast = 0;
  g_fanfare = 0;
  g_runSamples.clear();
  g_sampleTimer = 0;
  g_distAcc = 0;
  boy.jumpY = 0;
  boy.vy = 0;
  boy.onGround = true;
  boy.invuln = 0;
  boy.phase = 0;
  g_downHeld = false;
  auto take = [](int i) {
    if (g_stock[i] > 0) {
      g_stock[i]--;
      return true;
    }
    return false;
  };
  g_doubleJump = take(0);
  g_jumpsLeft = g_doubleJump ? 2 : 1;
  g_shield = take(1);
  g_magnet = take(2);
  g_boost = take(3) ? 300.0f : 0;
  g_pillow = take(4);
  g_slow = 0;
  g_event = -1;
  g_eventTime = 0;
  g_eventCooldown = 600 + Rand01() * 300;
  g_lastEvent = -1;
  g_combo = 0;
  g_comboTimer = 0;
  g_bestComboRun = 0;
  g_hurtFlash = 0;
  g_shake = 0;
  g_magnetTimer = 0;
  g_goldX2 = 0;
  g_timeWarp = 0;
  g_featherTime = 0;
  g_pickupTimer = 700 + Rand01() * 300;
  g_dropTimer = 120;
  g_biome = 0;
  g_biomeBanner = 150;
  g_caveClean = false;
  g_caveCleared = false;
  g_caveCleans = 0;
  g_weather = 0;
  g_missionToastTime = 0;
  g_fogGold = 0;
  g_gemsRun = 0;
  g_gemStreak = 0;
  g_gemBonuses = 0;
  g_weekNew = false;
  g_newBest = false;
  g_chaseGap = 520;
  g_petX = boy.x - 55;
  g_petY = GroundY() - 90;
  g_petChain = 0;
  g_petBonusKind = 0;
  g_petGoldTime = 0;
  g_petGuard = 0;
  g_boss = false;
  g_bossTime = 0;
  g_bossGap = 280;
  g_nextBoss = g_mode == 3 ? 600 : 1200;
  g_bossKills = 0;
  SaveProgress();
  state = 1;
}

void Burst(float x, float y, bool big) {
  int n = big ? 20 : 12;
  for (int i = 0; i < n; i++) {
    float a = Rand01() * PI_F * 2;
    float s = Rand01() * 3.2f + 0.8f;
    Particle p;
    p.x = x;
    p.y = y;
    p.vx = cosf(a) * s;
    p.vy = sinf(a) * s - 1.2f;
    p.life = 1;
    p.r = Rand01() * 2.2f + 1;
    p.c = Rand01() < 0.5f ? RGB(255, 217, 74) : RGB(255, 242, 176);
    parts.push_back(p);
  }
}

void Dust(float x, float y, int n) {
  for (int i = 0; i < n; i++) {
    Particle p;
    p.x = x + (Rand01() - 0.5f) * 20;
    p.y = y - Rand01() * 4;
    p.vx = (Rand01() - 0.5f) * 2 - 1;
    p.vy = -Rand01() * 1.2f;
    p.life = 0.6f;
    p.r = Rand01() * 2 + 1;
    p.c = RGB(200, 160, 110);
    parts.push_back(p);
  }
}

bool CoinHitsObstacle(const Coin& c, const Rock& r) {
  return c.x + 34 > r.x && c.x - 34 < r.x + r.w && c.h + 34 > r.bottom && c.h - 34 < r.h;
}

void SpawnCoinGroup() {
  int n = 3 + (int)(Rand01() * 3);
  float barChance = EventActive() ? g_events[g_event].barChance : 0.12f;
  bool isBar = Rand01() < barChance;
  float baseH = 24 + Rand01() * 70;
  bool arc = Rand01() < 0.4f;
  for (int i = 0; i < n; i++) {
    Coin c;
    c.h = arc ? baseH + sinf((i / (float)std::max(1, n - 1)) * PI_F) * 50 : baseH;
    c.x = W + 40.0f + i * 34.0f;
    c.rot = Rand01() * PI_F;
    c.bar = isBar && i == n / 2;
    float gemChance = EventActive() ? g_events[g_event].gemChance : 0.05f;
    c.gem = !c.bar && Rand01() < gemChance;

    /* не спавним монету внутри препятствия */
    bool blocked = false;
    for (const Rock& r : rocks) {
      if (CoinHitsObstacle(c, r)) {
        blocked = true;
        break;
      }
    }
    if (!blocked) coins.push_back(c);
  }
}

void GameOver() {
  state = 2;
  boy.invuln = 0;
  g_runSamples.push_back(score);
  g_wallet += score;
  g_statRuns++;
  g_statCoins += score;
  g_statBestCombo = std::max(g_statBestCombo, g_bestComboRun);
  g_bestGpm = std::max(g_bestGpm, GoldPerMinute());
  SaveProgress();
  CheckAchievements();
  if (g_daily) {
    g_dailyDate = TodayStamp();
    g_dailyBest = std::max(g_dailyBest, score);
    SaveDaily();
  }
  if (score > best) {
    g_newBest = true;
    best = score;
    SaveBest(best);
  }
  if (g_meters > bestMeters) {
    bestMeters = g_meters;
    SaveBestMeters(bestMeters);
  }
  if (score > g_weekBest) {
    g_weekBest = score;
    g_weekKey = MondayStamp();
    g_wallet += 50; /* награда за недельный рекорд */
    g_weekNew = true;
    SaveWeekly();
  }
}

/* сброс всех рекордов */
void ResetRecords() {
  best = 0;
  bestMeters = 0;
  g_statBestCombo = 0;
  g_bestGpm = 0;
  g_statCoins = 0;
  g_weekBest = 0;
  SaveBest(0);
  SaveBestMeters(0);
  SaveProgress();
  SaveWeekly();
}

void Jump() {
  if (state != 1 || IsDucking() || g_jumpsLeft <= 0) return;
  g_jumpsLeft--;
  boy.vy = JUMP_V;
  boy.onGround = false;
  Dust(boy.x, GroundY(), 6);
  if (BeginSound(1, 300)) PlaySoundObj(sJump);
}

void HandleAction() {
  if (state == 5) {
    state = 1;
    return;
  }
  if (state != 1) {
    Reset();
    return;
  }
  Jump();
}

void OpenSettings() {
  g_settingsReturn = 0;
  state = 3;
}

/* сколько золота реально уйдёт при покупке строки i (0 — покупка невозможна) */
int PriceToSpend(int i) {
  if (g_shopPage == 0) {
    if (i < 0 || i >= 7) return 0;
    bool maxed = (i == 5 && g_permHeart >= 3) || (i == 6 && g_permMagnet >= 1);
    if (maxed || g_wallet < g_items[i].price) return 0;
    return g_items[i].price;
  }
  if (g_shopPage == 1) {
    if (i < 0 || i >= SKIN_COUNT) return 0;
    bool full = g_achMask == (1 << ACH_COUNT) - 1;
    bool owned = (g_skinOwned & (1 << i)) != 0 || (i == SKIN_COUNT - 1 && full);
    if (owned || i == SKIN_COUNT - 1 || g_wallet < g_skins[i].price) return 0;
    return g_skins[i].price;
  }
  if (i == 0) return (!g_petOwned && g_wallet >= 300) ? 300 : 0;
  if (i == 1) return (g_petOwned && g_petMagnetLvl < 3 && g_wallet >= 200) ? 200 : 0;
  return (g_petOwned && g_petSkin < 2 && g_wallet >= 100) ? 100 : 0;
}

void TryBuy(int i) {
  if (g_confirmBuy != i) {
    /* дорогая покупка: сначала подтверждение */
    if (PriceToSpend(i) >= 200) {
      g_confirmBuy = i;
      if (BeginSound(0, 80)) PlaySoundObj(sCoin);
      return;
    }
  } else {
    g_confirmBuy = -1;
  }
  if (g_shopPage == 2) {
    if (i == 0) {
      if (g_petOwned) return;
      if (g_wallet < 300) {
        if (BeginSound(4, 1200)) PlaySoundObj(sHit);
        return;
      }
      g_wallet -= 300;
      g_petOwned = 1;
      SavePermanent();
      SaveProgress();
      if (BeginSound(3, 500)) PlaySoundObj(sBar);
    } else if (i == 1) {
      if (g_petMagnetLvl >= 3 || !g_petOwned) {
        if (BeginSound(4, 1200)) PlaySoundObj(sHit);
        return;
      }
      if (g_wallet < 200) {
        if (BeginSound(4, 1200)) PlaySoundObj(sHit);
        return;
      }
      g_wallet -= 200;
      g_petMagnetLvl++;
      SavePermanent();
      SaveProgress();
      if (BeginSound(3, 500)) PlaySoundObj(sBar);
    } else {
      if (g_petSkin >= 2 || !g_petOwned) {
        if (BeginSound(4, 1200)) PlaySoundObj(sHit);
        return;
      }
      if (g_wallet < 100) {
        if (BeginSound(4, 1200)) PlaySoundObj(sHit);
        return;
      }
      g_wallet -= 100;
      g_petSkin++;
      SavePermanent();
      SaveProgress();
      if (BeginSound(3, 500)) PlaySoundObj(sBar);
    }
    return;
  }
  if (g_shopPage == 1) {
    if (i < 0 || i >= SKIN_COUNT) return;
    if (i == SKIN_COUNT - 1) {
      if (g_achMask != (1 << ACH_COUNT) - 1) {
        if (BeginSound(4, 1200)) PlaySoundObj(sHit);
        return;
      }
      g_skinSel = i;
      SaveSkins();
      if (BeginSound(3, 500)) PlaySoundObj(sBar);
      return;
    }
    int bit = 1 << i;
    if (g_skinOwned & bit) {
      g_skinSel = i;
      SaveSkins();
      if (BeginSound(3, 500)) PlaySoundObj(sBar);
      return;
    }
    if (g_wallet < g_skins[i].price) {
      if (BeginSound(4, 1200)) PlaySoundObj(sHit);
      return;
    }
    g_wallet -= g_skins[i].price;
    g_skinOwned |= bit;
    g_skinSel = i;
    SaveSkins();
    SaveProgress();
    if (BeginSound(3, 500)) PlaySoundObj(sBar);
    return;
  }
  if (i < 0 || i >= 7) return;
  if (i >= 5) {
    int& lvl = i == 5 ? g_permHeart : g_permMagnet;
    int maxLvl = i == 5 ? 3 : 1;
    if (lvl >= maxLvl) {
      if (BeginSound(4, 1200)) PlaySoundObj(sHit);
      return;
    }
    if (g_wallet < g_items[i].price) {
      if (BeginSound(4, 1200)) PlaySoundObj(sHit);
      return;
    }
    g_wallet -= g_items[i].price;
    lvl++;
    SavePermanent();
    SaveProgress();
    if (BeginSound(3, 500)) PlaySoundObj(sBar);
    return;
  }
  if (g_wallet < g_items[i].price) {
    if (BeginSound(4, 1200)) PlaySoundObj(sHit);
    return;
  }
  g_wallet -= g_items[i].price;
  g_stock[i]++;
  SaveProgress();
  if (BeginSound(3, 500)) PlaySoundObj(sBar);
}

/* скупить по одному все доступные предметы */
void BuyAllAffordable() {
  int spent = 0;
  for (int i = 0; i < 7; i++) {
    bool maxed = (i == 5 && g_permHeart >= 3) || (i == 6 && g_permMagnet >= 1);
    if (maxed || g_wallet < g_items[i].price) continue;
    g_wallet -= g_items[i].price;
    spent += g_items[i].price;
    if (i == 5) g_permHeart++;
    else if (i == 6) g_permMagnet = 1;
    else g_stock[i]++;
  }
  bool full = g_achMask == (1 << ACH_COUNT) - 1;
  for (int i = 0; i < SKIN_COUNT; i++) {
    bool owned = (g_skinOwned & (1 << i)) != 0 || (i == SKIN_COUNT - 1 && full);
    if (owned || (i == SKIN_COUNT - 1 && !full) || g_wallet < g_skins[i].price) continue;
    g_wallet -= g_skins[i].price;
    spent += g_skins[i].price;
    g_skinOwned |= (1 << i);
    g_skinSel = i;
  }
  if (!g_petOwned && g_wallet >= 300) {
    g_wallet -= 300;
    spent += 300;
    g_petOwned = 1;
  }
  if (g_petOwned && g_petMagnetLvl < 3 && g_wallet >= 200) {
    g_wallet -= 200;
    spent += 200;
    g_petMagnetLvl++;
  }
  if (g_petOwned && g_petSkin < 2 && g_wallet >= 100) {
    g_wallet -= 100;
    spent += 100;
    g_petSkin++;
  }
  if (spent > 0) {
    SavePermanent();
    SaveSkins();
    SaveProgress();
    AfterPurchase(g_wallet + spent);
    if (BeginSound(3, 500)) PlaySoundObj(sBar);
  } else if (BeginSound(4, 1200)) {
    PlaySoundObj(sHit);
  }
}

/* золотые искры при покупке (рисуются поверх панели магазина) */
void CoinBurst() {
  float bx = W * 0.5f + 120;
  float by = H * 0.5f;
  if (g_shopRows[g_shopSel].right > 0) {
    bx = (float)(g_shopRows[g_shopSel].right - 80);
    by = (float)((g_shopRows[g_shopSel].top + g_shopRows[g_shopSel].bottom) / 2);
  }
  for (int i = 0; i < 14; i++) {
    Particle p;
    float a = Rand01() * PI_F * 2;
    float s = 1.0f + Rand01() * 2.4f;
    p.x = bx;
    p.y = by;
    p.vx = cosf(a) * s;
    p.vy = sinf(a) * s - 1.5f;
    p.life = 1.0f;
    p.r = 1.5f + Rand01() * 2.5f;
    p.c = Rand01() < 0.5f ? RGB(255, 217, 74) : RGB(255, 180, 60);
    g_shopParts.push_back(p);
  }
}

/* конфетти при новом рекорде */
void SpawnConfetti() {
  const COLORREF cols[6] = {RGB(255, 217, 74),  RGB(255, 138, 80), RGB(120, 220, 140),
                           RGB(138, 180, 255), RGB(255, 138, 224), RGB(255, 242, 176)};
  for (int i = 0; i < 60; i++) {
    Particle p;
    p.x = Rand01() * W;
    p.y = -10 - Rand01() * 40;
    p.vx = (Rand01() - 0.5f) * 1.6f;
    p.vy = 1.2f + Rand01() * 2.2f;
    p.life = 1;
    p.r = 2 + Rand01() * 3;
    p.c = cols[(int)(Rand01() * 6) % 6];
    g_confetti.push_back(p);
  }
}

/* эффекты успешной покупки: вибрация, искры и всплывающая цена */std::wstring ShopRowName(int idx) {
  if (g_shopPage == 0 && idx >= 0 && idx < 7) return g_items[idx].name;
  if (g_shopPage == 1 && idx >= 0 && idx < SKIN_COUNT) return g_skins[idx].name;
  if (g_shopPage == 2) {
    return idx == 0 ? L"Птица-компаньон" : (idx == 1 ? L"Радиус питомца +1" : L"Скин питомца");
  }
  return L"предмет";
}

void AfterPurchase(int before, const std::wstring& label) {
  if (g_wallet >= before) return;
  Rumble(20000, 150);
  CoinBurst();
  FloatLabel fl;
  fl.x = W * 0.5f + 120;
  fl.y = H * 0.5f - 40;
  if (g_shopRows[g_shopSel].right > 0) {
    fl.x = (float)(g_shopRows[g_shopSel].right - 90);
    fl.y = (float)g_shopRows[g_shopSel].top;
  }
  fl.text = L"\u2212" + std::to_wstring(before - g_wallet);
  fl.life = 1.0f;
  g_floatLabels.push_back(fl);
  g_purchaseLog.push_back((label.empty() ? ShopRowName(g_shopSel) : label) + L" " + fl.text);
  if (g_purchaseLog.size() > 5) g_purchaseLog.erase(g_purchaseLog.begin());
}

void HandleClick(int x, int y) {
  if (state == 5) {
    if (InRect(g_pauseRestart, x, y)) {
      Reset();
    } else if (InRect(g_pauseMenu, x, y)) {
      state = 0;
    } else if (InRect(g_pauseSettings, x, y)) {
      g_settingsReturn = 5;
      state = 3;
    } else {
      state = 1;
    }
    return;
  }
  if (state == 6) {
    if (InRect(g_backBtn, x, y)) state = 0;
    return;
  }
  if (state == 7) {
    if (g_confirmReset) {
      if (InRect(g_resetYes, x, y)) {
        ResetRecords();
        g_confirmReset = false;
        if (BeginSound(3, 400)) PlaySoundObj(sBar);
      } else if (InRect(g_resetNo, x, y)) {
        g_confirmReset = false;
        if (BeginSound(1, 150)) PlaySoundObj(sHit);
      }
      return;
    }
    if (InRect(g_resetBtn, x, y)) {
      g_confirmReset = true;
      if (BeginSound(0, 80)) PlaySoundObj(sCoin);
      return;
    }
    if (InRect(g_backBtn, x, y)) state = 0;
    return;
  }

  if (state == 4) {
    if (g_confirmBuy != -1) {
      if (InRect(g_confirmYes, x, y)) {
        int idx = g_confirmBuy;
        int before = g_wallet;
        if (idx == -2) {
          g_confirmBuy = -1;
          BuyAllAffordable();
        } else {
          g_confirmBuy = idx;
          TryBuy(idx);
        }
        AfterPurchase(before, idx == -2 ? L"всё доступное" : L"");
      } else if (InRect(g_confirmNo, x, y)) {
        g_confirmBuy = -1;
        if (BeginSound(1, 150)) PlaySoundObj(sHit);
      }
      return;
    }
    /* клик по вкладке магазина */
    for (int i = 0; i < 3; i++) {
      if (InRect(g_shopTabRects[i], x, y)) {
        if (g_shopPage != i) SetShopPage(i);
        return;
      }
    }
    if (InRect(g_buyAllBtn, x, y)) {
      if (AffordableAllTotal() >= 200) {
        g_confirmBuy = -2;
      } else {
        BuyAllAffordable();
      }
      return;
    }
    int rows = g_shopPage == 0 ? 7 : (g_shopPage == 1 ? SKIN_COUNT : 3);
    for (int i = 0; i < rows; i++) {
      if (InRect(g_shopRows[i], x, y)) {
        g_shopSel = i;
        int before = g_wallet;
        TryBuy(i);
        AfterPurchase(before);
        return;
      }
    }
    if (InRect(g_backBtn, x, y)) state = 0;
    return;
  }

  if (state == 3) {
    if (InRect(g_sliderRect, x, y)) {
      int w = g_sliderRect.right - g_sliderRect.left;
      if (w > 0) {
        float v = std::clamp((x - g_sliderRect.left) / (float)w, 0.0f, 1.0f);
        v = floorf(v * 10 + 0.5f) / 10;
        if (v != g_volume) {
          g_volume = v;
          SaveVolume();
          if (g_volume > 0.001f) {
            PlaySoundObj(sCoin);
          } else {
            PlaySoundW(nullptr, nullptr, 0);
          }
        }
      }
      return;
    }
    if (InRect(g_backBtn, x, y)) state = g_settingsReturn;
    return;
  }

  if (state != 1) {
    if (InRect(g_settingsBtn, x, y)) {
      OpenSettings();
      return;
    }
    if (InRect(g_shopBtn, x, y)) {
      state = 4;
      g_shopSel = 0;
      return;
    }
    if (InRect(g_recordsBtn, x, y)) {
      state = 7;
      g_recordsAnim = 0;
      g_medalSoundPlayed = false;
      return;
    }
    Reset();
    return;
  }
  Jump();
}

void Update(float dt) {
  t += dt;

  for (int i = (int)parts.size() - 1; i >= 0; i--) {
    Particle& p = parts[(size_t)i];
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    p.vy += 0.12f * dt;
    p.life -= 0.025f * dt;
    if (p.life <= 0) parts.erase(parts.begin() + i);
  }

  if (g_hurtFlash > 0) g_hurtFlash = std::max(0.0f, g_hurtFlash - dt);
  if (g_recordToast > 0) g_recordToast = std::max(0.0f, g_recordToast - dt);
  if (g_fanfare > 0) {
    g_fanfare--;
    if (g_fanfare == 0 && BeginSound(2, 300)) PlaySoundObj(sGem);
  }
  if (g_shake > 0) g_shake = std::max(0.0f, g_shake - dt * (0.4f + g_shake * 0.08f));
  if (g_missionToastTime > 0) g_missionToastTime = std::max(0.0f, g_missionToastTime - dt);

  /* очередь уведомлений о достижениях */
  if (g_achToastTime > 0) {
    g_achToastTime -= dt;
    if (g_achToastTime <= 0) g_achToastId = -1;
  }
  if (g_achToastId < 0 && g_achNew) {
    for (int i = 0; i < ACH_COUNT; i++) {
      if (g_achNew & (1 << i)) {
        g_achNew &= ~(1 << i);
        g_achToastId = i;
        g_achToastTime = 200;
        break;
      }
    }
  }

  if (state != 1) {
    boy.phase += dt * 0.1f;
    /* фон в меню тоже живёт */
    duneOffset += 0.25f * dt;
    duneOffset2 += 0.4f * dt;
    return;
  }

  float gy = GroundY();

  /* побит рекорд по золоту в этом забеге */
  if (!g_recordPassed && best > 0 && score > best) {
    g_recordPassed = true;
    g_recordToast = 150;
    g_fanfare = 12;
    SpawnConfetti();
    g_flashColor = g_biomes[g_biome].star;
    g_hurtFlash = std::max(g_hurtFlash, 15.0f);
    if (BeginSound(3, 400)) PlaySoundObj(sCombo);
  }

  /* случайные события: идут с паузами между собой */
  g_fullAch = g_achMask == (1 << ACH_COUNT) - 1;
  if (g_event >= 0) {
    g_eventTime -= dt;
    if (g_eventTime <= 0) EndEvent();
  } else {
    g_eventCooldown -= dt;
    if (!g_eventWarned && g_eventCooldown < 120) {
      g_eventWarned = true;
      if (BeginSound(1, 150)) PlaySoundObj(sJump);
    }
    if (g_eventCooldown <= 0) StartEvent();
  }
  g_musicBoost = EventActive() && g_events[g_event].musicBoost;
  g_musicAnticipation = g_event < 0 && g_eventCooldown < 120;
  g_musicTone = g_event >= 0 ? (g_event % 7) - 3 : 0;

  /* комбо и временные бонусы */
  if (g_comboTimer > 0) {
    g_comboTimer -= dt;
    if (g_comboTimer <= 0) g_combo = 0;
  }
  if (g_magnetTimer > 0) g_magnetTimer = std::max(0.0f, g_magnetTimer - dt);
  if (g_featherTime > 0) g_featherTime = std::max(0.0f, g_featherTime - dt);
  if (g_goldX2 > 0) g_goldX2 = std::max(0.0f, g_goldX2 - dt);

  /* биом меняется каждые 400 м */
  {
    int pool = (g_achMask == (1 << ACH_COUNT) - 1) ? BIOME_COUNT : BIOME_COUNT - 1;
    int b = (g_meters / 400) % pool;
    if (b != g_biome) {
      if (g_biome == 6 && g_caveClean) {
        /* вышли из пещеры целыми: награда */
        g_caveCleared = true;
        g_caveCleans++;
        int reward = 100 * std::min(3, g_caveCleans); /* серия повышает награду */
        g_wallet += reward;
        SaveProgress();
        g_missionToast = L"Пещера пройдена без урона! +" + std::to_wstring(reward) + L" золота";
        g_missionToastTime = 180;
        if (BeginSound(3, 500)) PlaySoundObj(sBar);
      }
      g_biome = b;
      g_caveClean = b == 6;
      g_biomeBanner = 150;
      int wr = std::min(5, (int)(Rand01() * 6));
      if (b == 5 && Rand01() < 0.5f) wr = 4; /* в «Ледяной ночи» часто снег */
      if (b == 6 && Rand01() < 0.6f) wr = 5; /* в «Кристальной пещере» блеск */
      g_weather = wr;
    }
    if (g_biomeBanner > 0) g_biomeBanner = std::max(0.0f, g_biomeBanner - dt);
  }

  difficulty += (skill - difficulty) * std::min(1.0f, 0.02f * dt);
  worldSpeed = 5.5f + difficulty * 7.0f;
  if (g_boost > 0) {
    g_boost = std::max(0.0f, g_boost - dt);
    worldSpeed *= 1.6f;
  }
  if (g_slow > 0) {
    g_slow = std::max(0.0f, g_slow - dt);
    worldSpeed *= 0.55f;
  }
  if (EventActive()) worldSpeed *= g_events[g_event].speedMul;
  if (g_timeWarp > 0) {
    g_timeWarp = std::max(0.0f, g_timeWarp - dt);
    worldSpeed *= 0.6f;
  }
  boy.phase += dt * (0.16f + worldSpeed * 0.012f);

  /* питомец плавно летит за мальчиком */
  if (g_petOwned) {
    float targetX = boy.x - 55;
    float targetY = gy - boy.jumpY - 70 + sinf(t * 0.08f) * 10;
    g_petX += (targetX - g_petX) * std::min(1.0f, 0.08f * dt);
    g_petY += (targetY - g_petY) * std::min(1.0f, 0.08f * dt);
    if (g_petGoldTime > 0) {
      g_petGoldTime = std::max(0.0f, g_petGoldTime - dt);
    } else if (Rand01() < 0.0006f * dt) {
      /* редкий «золотой питомец» */
      g_petGoldTime = 300;
      if (BeginSound(3, 500)) PlaySoundObj(sCombo);
    }
    if (g_petGuard > 0) g_petGuard = std::max(0.0f, g_petGuard - dt);
  }

  /* «Погоня»: стена песка постепенно догоняет */
  if (g_mode == 2) {
    g_chaseGap -= (0.4f + difficulty * 2.2f) * dt;
    if (g_chaseGap <= 0) {
      g_chaseGap = 0;
      g_hurtFlash = 18;
      g_flashColor = RGB(220, 30, 30);
      g_shake = 12;
      if (BeginSound(5, 2200)) PlaySoundObj(sDeath);
      GameOver();
      return;
    }
  }

  duneOffset += worldSpeed * 0.15f * dt;
  duneOffset2 += worldSpeed * 0.3f * dt;
  groundOffset = fmodf(groundOffset + worldSpeed * dt, 40.0f);

  /* пройденные метры (40 px = 1 м) */
  g_distAcc += worldSpeed * dt;
  while (g_distAcc >= 40.0f) {
    g_distAcc -= 40.0f;
    g_meters++;
  }

  /* точка для мини-графика золота раз в секунду */
  if (++g_sampleTimer >= 60) {
    g_sampleTimer = 0;
    g_runSamples.push_back(score);
    if (g_runSamples.size() > 240) g_runSamples.erase(g_runSamples.begin());
  }

  /* босс-секция: гигантский валун раз в 1200 м */
  if (g_mode != 2 && !g_boss && g_meters >= g_nextBoss) {
    g_boss = true;
    g_bossTime = 720;
    g_bossGap = 280;
    Rumble(30000, 300);
    g_nextBoss = g_meters + (g_mode == 3 ? 600 : 1200);
    if (BeginSound(3, 700)) PlaySoundObj(sBar);
  }
  if (g_boss) {
    g_bossTime -= dt;
    g_bossGap -= (1.0f + difficulty * 2.2f) * dt;
    if (g_bossGap <= 0) {
      /* валун догнал: минус жизнь, секция закончена */
      g_bossGap = 0;
      g_boss = false;
      Rumble(60000, 400);
      lives--;
      boy.invuln = 70;
      g_combo = 0;
      g_hurtFlash = 18;
      g_flashColor = RGB(220, 30, 30);
      g_shake = 12;
      if (lives <= 0) {
        if (BeginSound(5, 2200)) PlaySoundObj(sDeath);
        GameOver();
        return;
      }
      if (BeginSound(4, 1200)) PlaySoundObj(sHit);
    } else if (g_bossTime <= 0) {
      /* выжил: награда */
      g_boss = false;
      g_bossKills++;
      score += g_mode == 3 ? 200 : 100;
      Burst(boy.x, GroundY() - 60, true);
      if (BeginSound(3, 500)) PlaySoundObj(sBar);
    }
  }

  /* прыжок */
  boy.jumpY += boy.vy * dt;
  boy.vy -= GRAVITY * dt;
  if (boy.jumpY <= 0) {
    if (!boy.onGround) Dust(boy.x, gy, 8);
    boy.jumpY = 0;
    boy.vy = 0;
    boy.onGround = true;
    g_jumpsLeft = (g_doubleJump || g_featherTime > 0) ? 2 : 1;
  }

  if (boy.invuln > 0) boy.invuln -= dt;

  /* золото */
  coinTimer -= dt;
  if (coinTimer <= 0) {
    SpawnCoinGroup();
    coinTimer = (std::max(25.0f, 65 - difficulty * 30) + Rand01() * 40) *
                (EventActive() ? g_events[g_event].coinMul : 1.0f) * (g_boss ? 0.7f : 1.0f);
  }

  /* камни */
  float rockMul = EventActive() ? g_events[g_event].rockMul : 1.0f;
  /* катящийся валун: 3 секунды красного «!», затем он выезжает */
  if (g_boulderWarn > 0) {
    g_boulderWarn -= dt;
    if (g_boulderWarn <= 0) {
      g_boulderWarn = 0;
      Rock r;
      r.x = W + 60;
      r.type = 6;
      r.w = 42 + Rand01() * 10; /* валун стал чуть больше */
      r.h = r.w;
      r.bottom = 0;
      rocks.push_back(r);
      rockTimer = (std::max(48.0f, 130 - difficulty * 70) + Rand01() * 25) * rockMul *
                  (g_boss ? 0.6f : 1.0f);
    }
  }
  if (rockMul > 0) {
    rockTimer -= dt;
    if (rockTimer <= 0) {
      Rock r;
      r.x = W + 60;
      int mode = EventActive() ? g_events[g_event].rockMode : -1;
      int type;
      if (mode == 1) {
        type = 1;
      } else if (mode == 2) {
        type = 2;
      } else {
        float roll = Rand01();
        if (roll < 0.42f) {
          type = 0;
        } else if (roll < 0.60f) {
          type = 1;
        } else if (roll < 0.74f) {
          type = 2;
        } else if (roll < 0.86f) {
          type = 4;
        } else if (roll < 0.94f) {
          type = 5;
        } else if (roll < 0.98f) {
          type = 3;
        } else {
          type = 6;
        }
      }
      if (mode == -1 && g_biome == 6 && Rand01() < 0.45f) {
        float rr = Rand01();
        type = rr < 0.4f ? 9 : (rr < 0.7f ? 7 : 8); /* мышь / сталактит / сталагмит в пещере */
      }
      r.type = type;
      if (type == 1) {
        /* летающая птица — пригнуться */
        r.w = 34 + Rand01() * 14;
        r.bottom = 42;
        r.h = r.bottom + 38 + Rand01() * 10;
      } else if (type == 2) {
        /* высокий валун — прыгать выше */
        r.w = 34 + Rand01() * 16;
        r.h = 46 + Rand01() * 14;
        r.bottom = 0;
      } else if (type == 3) {
        /* яма — перепрыгнуть целиком */
        r.w = 46 + Rand01() * 30;
        r.h = 2;
        r.bottom = 0;
      } else if (type == 4) {
        /* кактус — высокий, но узкий */
        r.w = 22 + Rand01() * 12;
        r.h = 52 + Rand01() * 24;
        r.bottom = 0;
      } else if (type == 5) {
        /* змея — низкая, но длинная */
        r.w = 38 + Rand01() * 18;
        r.h = 16;
        r.bottom = 0;
      } else if (type == 6) {
        /* катящийся валун */
        r.w = 42 + Rand01() * 10;
        r.h = r.w;
        r.bottom = 0;
      } else if (type == 7) {
        /* сталактит: под ним нужно пригнуться */
        r.w = 30 + Rand01() * 16;
        r.bottom = 44;
        r.h = r.bottom + 55 + Rand01() * 20;
      } else if (type == 8) {
        /* сталагмит: перепрыгнуть */
        r.w = 26 + Rand01() * 14;
        r.h = 34 + Rand01() * 18;
        r.bottom = 0;
      } else if (type == 9) {
        /* летучая мышь: волнообразный полёт */
        r.w = 34;
        r.bottom = 40;
        r.h = r.bottom + 24;
        r.gold = Rand01() < 0.2f; /* редкая золотая мышь */
      } else {
        /* обычный камень — перепрыгнуть */
        r.w = 26 + Rand01() * 18;
        r.h = 22 + Rand01() * 14;
        r.bottom = 0;
      }

      /* не ставим препятствие на монеты */
      bool blocked = false;
      for (const Coin& c : coins) {
        if (CoinHitsObstacle(c, r)) {
          blocked = true;
          break;
        }
      }
      if (blocked) {
        rockTimer = 12; /* подождём немного и попробуем снова */
      } else if (type == 6) {
        /* валун: сначала предупреждение, сам он появится через 3 секунды */
        g_boulderWarn = 180;
        rockTimer = 1e9f;
      } else {
        rocks.push_back(r);
        rockTimer = (std::max(48.0f, 130 - difficulty * 70) + Rand01() * 25) * rockMul *
                    (g_boss ? 0.6f : 1.0f);
      }
    }
  }

  float bx = boy.x;
  float feet = gy - boy.jumpY;

  for (int i = (int)coins.size() - 1; i >= 0; i--) {
    Coin& c = coins[(size_t)i];
    float prevX = c.x;
    c.x -= worldSpeed * dt;
    c.rot += 0.06f * dt;
    if (c.x < -50) {
      skill = std::max(0.0f, skill - 0.006f);
      coins.erase(coins.begin() + i);
      continue;
    }

    /* питомец-магнит: притягивает монеты к себе */
    if (g_petOwned) {
      float petR = 160.0f + g_petMagnetLvl * 60.0f;
      float dxp = g_petX - c.x;
      float dyp = g_petY - (gy - c.h);
      if (dxp * dxp + dyp * dyp < petR * petR) {
        float k = std::min(1.0f, 0.06f * dt);
        c.x += dxp * k;
        c.h -= dyp * k;
      }
    }

    /* питомец подбирает монеты рядом с собой */
    if (g_petOwned) {
      float pcy = gy - c.h;
      if (fabsf(c.x - g_petX) < 60 && fabsf(pcy - g_petY) < 60) {
        int v = c.gem ? 10 : (c.bar ? 5 : 1);
        if (c.gem) g_gemsRun++;
        if (g_petGoldTime > 0) v *= 2;
        if (g_weather == 2) {
          v *= 2;
          g_fogGold += v;
        }
        score += v;
        Burst(c.x, pcy, c.bar || c.gem);
        g_petChain++;
        if (g_petChain >= 10) {
          /* награда за серию из 10 монет: золото -> магнит -> звезда */
          g_petChain = 0;
          if (g_petBonusKind == 0) {
            score += 15;
            if (BeginSound(3, 500)) PlaySoundObj(sBar);
          } else if (g_petBonusKind == 1) {
            g_magnetTimer = std::max(g_magnetTimer, 600.0f);
            if (BeginSound(3, 500)) PlaySoundObj(sCoin);
          } else {
            boy.invuln = std::max(boy.invuln, 180.0f);
            if (BeginSound(3, 500)) PlaySoundObj(sCombo);
          }
          g_petBonusKind = (g_petBonusKind + 1) % 3;
          Burst(g_petX, g_petY, true);
        }
        coins.erase(coins.begin() + i);
        continue;
      }
    }

    float boyH = IsDucking() ? 35.0f : 65.0f;

    /* магнетизм: монета рядом с мальчиком быстро подтягивается к нему */
    {
      bool magnetOn = g_magnet || g_magnetTimer > 0 || g_permMagnet > 0;
      float magnetR = magnetOn ? 130.0f : 50.0f;
      float magnetH = magnetOn ? 130.0f : 65.0f;
      float dx = fabsf(c.x - bx);
      float boyCenterH = boy.jumpY + boyH * 0.5f;
      float dh = boyCenterH - c.h;
      if (dx < magnetR && fabsf(dh) < magnetH) c.h += dh * std::min(1.0f, 0.3f * dt);
    }

    /* за кадр монета пролетает несколько пикселей — проверяем весь отрезок пути */
    float minX = std::min(prevX, c.x);
    float maxX = std::max(prevX, c.x);
    float cy = gy - c.h;
    if (maxX > bx - 30 && minX < bx + 30 && cy > feet - boyH - 10 && cy < feet + 14) {
      int mult = std::min(5, 1 + g_combo / 8);
      int base = c.gem ? 10 : (c.bar ? 5 : 1);
      int gained = base * mult * (g_goldX2 > 0 ? 2 : 1) * (g_weather == 2 ? 2 : 1);
      score += gained;
      if (g_weather == 2) g_fogGold += gained;
      if (c.gem) {
        g_gemsRun++;
        g_gemStreak++;
        if (g_gemStreak >= 5) {
          /* кристальная серия: бонус за 5 самоцветов подряд */
          g_gemStreak = 0;
          g_gemBonuses++;
          score += 25;
          Burst(c.x, cy, true);
          if (BeginSound(3, 500)) PlaySoundObj(sCombo);
        }
      } else {
        g_gemStreak = 0;
      }
      g_combo += c.gem ? 2 : 1; /* самоцвет даёт двойное комбо */
      g_comboTimer = 120;
      g_bestComboRun = std::max(g_bestComboRun, g_combo);
      if (!g_comboRecordPassed && g_statBestCombo > 0 && g_combo > g_statBestCombo) {
        g_comboRecordPassed = true;
        g_flashColor = g_biomes[g_biome].star;
        g_hurtFlash = std::max(g_hurtFlash, 12.0f);
      }
      if (g_mode == 2) {
        g_chaseGap = std::min(600.0f, g_chaseGap + (c.gem ? 40 : (c.bar ? 30 : 12)));
      }
      skill = skill + (c.bar ? 0.03f : 0.008f); /* без верхнего предела, но медленнее */
      Burst(c.x, cy, c.bar || c.gem);
      if (g_combo % 8 == 0 && BeginSound(3, 300)) PlaySoundObj(sCombo);
      if (c.gem) {
        if (BeginSound(3, 500)) PlaySoundObj(sGem);
      } else if (c.bar) {
        if (BeginSound(3, 500)) PlaySoundObj(sBar);
      } else {
        ULONGLONG now = GetTickCount64();
        if (now - g_lastCoinTick >= 80 && BeginSound(2, 240)) {
          g_lastCoinTick = now;
          PlaySoundObj(sCoin);
        }
      }
      coins.erase(coins.begin() + i);
    }
  }

  for (int i = (int)rocks.size() - 1; i >= 0; i--) {
    Rock& r = rocks[(size_t)i];
    r.x -= worldSpeed * dt;
    if (r.type == 6) r.x -= 1.5f * dt; /* катящийся валун догоняет быстрее */
    if (r.type == 9) {
      /* летучая мышь: волнообразный полёт */
      r.bottom = 40 + sinf(r.x * 0.02f) * 26;
      r.h = r.bottom + 24;
      if (!r.squeaked && r.x < W - 20) {
        r.squeaked = true;
        if (BeginSound(0, 80)) PlaySoundObj(sBat);
      }
    }
    if (r.x < -80) {
      rocks.erase(rocks.begin() + i);
      continue;
    }
    float rTop = gy - r.h;
    float rBottom = gy - r.bottom;
    float boyH = IsDucking() ? 35.0f : 65.0f;
    float bx1 = bx - 12;
    float bx2 = bx + 14;
    float boyTop = feet - boyH;
    float boyBottom = feet - 2;
    bool hit;
    if (r.type == 3) {
      /* яма: опасна, только если бежишь по земле */
      hit = boy.jumpY < 6 && r.x + r.w > bx1 && r.x < bx2;
    } else {
      hit = r.x + r.w > bx1 && r.x < bx2 && boyBottom > rTop && boyTop < rBottom;
    }
    if (hit && r.type == 9 && r.gold) {
      /* золотая мышь: бонус вместо урона */
      score += 30;
      g_flashColor = RGB(255, 217, 74);
      g_hurtFlash = std::max(g_hurtFlash, 12.0f);
      if (BeginSound(3, 300)) PlaySoundObj(sCoin);
      Burst(r.x + r.w * 0.5f, rTop, true);
      rocks.erase(rocks.begin() + i);
      continue;
    }
    if (hit) {
      rocks.erase(rocks.begin() + i);
      float hitX = r.x + r.w * 0.5f;

      if (boy.invuln > 0) {
        continue;
      }
      if (g_boost > 0) {
        /* реактивное ускорение: сносим препятствие */
        Burst(hitX, rTop, true);
        continue;
      }
      if (g_shield) {
        /* щит лопается */
        g_shield = false;
        boy.invuln = 70;
        Burst(hitX, rTop, true);
        if (BeginSound(3, 500)) PlaySoundObj(sBar);
        continue;
      }
      if (g_pillow) {
        /* подушка: не теряем жизнь, но теряем скорость */
        g_pillow = false;
        boy.invuln = 80;
        g_slow = 80;
        Dust(hitX, gy - 10, 12);
        if (BeginSound(4, 1200)) PlaySoundObj(sHit);
        continue;
      }

      if (g_petOwned && g_petGuard <= 0) {
        /* питомец-щит: ловит удар и уходит на перезарядку */
        g_petGuard = 600;
        boy.invuln = 50;
        Burst(hitX, rTop, true);
        if (BeginSound(4, 800)) PlaySoundObj(sCombo);
        continue;
      }

      lives--;
      boy.invuln = 70;
      skill = std::max(0.0f, skill - 0.22f);
      g_combo = 0;
      g_comboTimer = 0;
      g_petChain = 0;
      g_gemStreak = 0;
      g_caveClean = false;
      g_hurtFlash = 18;
      g_flashColor = RGB(220, 30, 30);
      g_shake = 10;
      Rumble(40000, 220);
      if (g_mode == 2) g_chaseGap = std::max(0.0f, g_chaseGap - 120);
      Dust(r.x, gy - 10, 10);
      if (lives <= 0) {
        /* смерть: замедленный семпл, а если файла нет — низкий тон */
        if (BeginSound(5, 2200)) PlaySoundObj(sDeath);
        GameOver();
        return;
      }
      /* урон */
      if (BeginSound(4, 1200)) PlaySoundObj(sHit);
    }
  }

  /* падающие капли в Кристальной пещере и сосульки в Ледяной ночи */
  if (g_biome == 6 || g_biome == 5) {
    g_dropTimer -= dt;
    if (g_dropTimer <= 0) {
      Drop d;
      d.x = 40 + Rand01() * (W - 80);
      d.y = -10;
      d.vy = 3.0f + difficulty * 2.0f;
      drops.push_back(d);
      g_dropTimer = 50 + Rand01() * 90;
    }
  }
  for (int i = (int)drops.size() - 1; i >= 0; i--) {
    Drop& d = drops[(size_t)i];
    d.y += d.vy * dt;
    if (d.y >= gy) {
      /* всплеск о землю */
      for (int k = 0; k < 4; k++) {
        Particle p;
        p.x = d.x;
        p.y = gy;
        p.vx = (Rand01() - 0.5f) * 3;
        p.vy = -Rand01() * 2.5f;
        p.life = 0.5f;
        p.r = Rand01() * 1.8f + 1;
        p.c = RGB(140, 230, 255);
        parts.push_back(p);
      }
      drops.erase(drops.begin() + i);
      continue;
    }
    float boyH = IsDucking() ? 35.0f : 65.0f;
    float feetY = gy - boy.jumpY;
    if (d.x > boy.x - 14 && d.x < boy.x + 14 && d.y > feetY - boyH && d.y < feetY + 4) {
      drops.erase(drops.begin() + i);
      if (boy.invuln > 0) continue;
      lives--;
      boy.invuln = 70;
      g_combo = 0;
      g_comboTimer = 0;
      g_caveClean = false;
      g_hurtFlash = 18;
      g_flashColor = RGB(220, 30, 30);
      g_shake = 10;
      Rumble(40000, 220);
      if (lives <= 0) {
        if (BeginSound(5, 2200)) PlaySoundObj(sDeath);
        GameOver();
        return;
      }
      if (BeginSound(4, 1200)) PlaySoundObj(sHit);
    }
  }

  /* подбираемые бонусы */
  g_pickupTimer -= dt;
  if (g_pickupTimer <= 0) {
    Pickup p;
    p.x = W + 40;
    p.h = 60 + Rand01() * 90;
    p.type = std::min(7, (int)(Rand01() * 8));
    p.rot = Rand01() * PI_F;
    pickups.push_back(p);
    g_pickupTimer = 900 + Rand01() * 600;
  }
  for (int i = (int)pickups.size() - 1; i >= 0; i--) {
    Pickup& p = pickups[(size_t)i];
    p.x -= worldSpeed * dt;
    p.rot += 0.05f * dt;
    if (p.x < -40) {
      pickups.erase(pickups.begin() + i);
      continue;
    }
    float py = gy - p.h;
    if (fabsf(p.x - bx) < 32 && py > feet - 80 && py < feet + 14) {
      if (p.type == 0) {
        g_shield = true;
      } else if (p.type == 1) {
        g_magnetTimer = 600;
      } else if (p.type == 2) {
        g_goldX2 = 600;
      } else if (p.type == 3) {
        boy.invuln = 300; /* звезда: 5 секунд неуязвимости */
      } else if (p.type == 4) {
        g_timeWarp = 300; /* часы: замедление мира */
      } else if (p.type == 5) {
        lives = std::min(3 + g_permHeart, lives + 1); /* сердце: +1 жизнь */
      } else if (p.type == 6) {
        /* золотая жила: волна монет впереди */
        for (int j = 0; j < 7; j++) {
          Coin c;
          c.x = bx + 200 + j * 46;
          c.h = 45 + sinf(j / 6.0f * PI_F) * 75;
          c.gem = j == 3;
          coins.push_back(c);
        }
      } else {
        g_featherTime = 900; /* перо: двойной прыжок на 15 секунд */
      }
      Burst(p.x, py, true);
      if (BeginSound(3, 500)) PlaySoundObj(sBar);
      g_flashColor = g_biomes[g_biome].star;
      g_hurtFlash = std::max(g_hurtFlash, 12.0f);
      pickups.erase(pickups.begin() + i);
    }
  }

  /* золотой метеор: редкая россыпь золота с неба */
  if (EventActive() && g_events[g_event].meteorRain) meteorTimer = std::min(meteorTimer, 25.0f);
  meteorTimer -= dt;
  if (meteorTimer <= 0) {
    Meteor m;
    m.x = W * 0.7f + Rand01() * W * 0.25f;
    m.y = -30;
    m.vx = -1.2f;
    m.vy = 2.2f + Rand01();
    meteors.push_back(m);
    meteorTimer = 1600 + Rand01() * 1200;
  }
  for (int i = (int)meteors.size() - 1; i >= 0; i--) {
    Meteor& m = meteors[(size_t)i];
    m.x += m.vx * dt;
    m.y += m.vy * dt;
    m.vy += 0.08f * dt;

    /* предупреждение перед ударом */
    if (!m.warned && m.y > gy - 220 && m.y > 0) {
      m.warned = true;
      if (BeginSound(0, 100)) PlaySoundObj(sHit);
    }

    /* метеор опасен: попадание отнимает жизнь */
    float boyH = IsDucking() ? 35.0f : 65.0f;
    float feet = gy - boy.jumpY;
    if (m.x > boy.x - 26 && m.x < boy.x + 26 && m.y > feet - boyH - 12 && m.y < feet + 8) {
      Burst(m.x, m.y, true);
      g_shake = 12;
      g_hurtFlash = 18;
      g_flashColor = RGB(220, 30, 30);
      if (boy.invuln <= 0) {
        if (g_shield) {
          g_shield = false;
          boy.invuln = 50;
          if (BeginSound(3, 300)) PlaySoundObj(sBar);
        } else {
          lives--;
          boy.invuln = 70;
          g_combo = 0;
          g_comboTimer = 0;
          Rumble(24000, 250);
          if (lives <= 0) {
            if (BeginSound(5, 2200)) PlaySoundObj(sDeath);
            GameOver();
            return;
          }
        }
      }
      meteors.erase(meteors.begin() + i);
      continue;
    }

    if (m.y >= gy - 12) {
      Burst(m.x, gy - 20, true);
      g_flashColor = RGB(255, 217, 74);
      g_hurtFlash = std::max(g_hurtFlash, 14.0f);
      if (BeginSound(3, 400)) PlaySoundObj(sHit);
      for (int j = 0; j < 5; j++) {
        Coin c;
        c.x = m.x - 60 + j * 30;
        c.h = 30 + sinf(j / 4.0f * PI_F) * 60;
        c.bar = j == 2;
        c.gem = j == 1 || j == 3;
        coins.push_back(c);
      }
      meteors.erase(meteors.begin() + i);
      /* иногда после падения начинается метеорный дождь */
      if (Rand01() < 0.35f) {
        for (int k = 0; k < 2; k++) {
          Meteor m2;
          m2.x = W * 0.65f + Rand01() * W * 0.3f;
          m2.y = -40 - k * 140;
          m2.vx = -1.2f;
          m2.vy = 2.4f + Rand01();
          meteors.push_back(m2);
        }
      }
    }
  }

  CheckDailyMissions();

  /* пыль от событий */
  if (EventActive() && g_events[g_event].fx == 2 && Rand01() < 0.12f * dt) {
    Dust(Rand01() * W, GroundY(), 1);
  }
}

/* ---------- отрисовка ---------- */

void DrawStars(HDC dc, float gy, const Biome& bio) {
  for (const Star& s : stars) {
    float tw = 0.5f + 0.5f * sinf(t * 0.05f + s.p);
    COLORREF c = Blend(bio.skyTop, bio.star, 0.35f + 0.65f * tw);
    FillEllipseC(dc, s.x * W, s.y * gy, s.r, s.r, c);
  }
}

void DrawMoon(HDC dc, float gy, const Biome& bio) {
  float mx = W * 0.82f;
  float my = gy * 0.22f;
  float mr = std::min(W, H) * 0.06f;
  float skyFrac = std::clamp(my / std::max(1.0f, gy * 0.55f), 0.0f, 1.0f);
  COLORREF base = Blend(bio.skyTop, bio.skyMid, skyFrac);
  for (int i = 32; i >= 1; i--) {
    float f = i / 32.0f;
    float g = 1.0f - f;
    COLORREF c = Blend(base, RGB(255, 230, 150), g * g * g);
    FillEllipseC(dc, mx, my, mr * (0.5f + 2.6f * f), mr * (0.5f + 2.6f * f), c);
  }
  FillEllipseC(dc, mx, my, mr, mr, RGB(255, 233, 176));
}

void DrawDunes(HDC dc, float gy, const Biome& bio) {
  float o1 = fmodf(duneOffset, 320.0f);
  for (float x = -o1 - 160; x < W + 320; x += 320) {
    FillEllipseC(dc, x + 160, gy, 175, 55, bio.dune1);
  }
  float o2 = fmodf(duneOffset2, 240.0f);
  for (float x = -o2 - 120; x < W + 240; x += 240) {
    FillEllipseC(dc, x + 120, gy, 130, 30, bio.dune2);
  }
}

void DrawGround(HDC dc, float gy, const Biome& bio) {
  GradientRect(dc, 0, (int)gy, W, H - (int)gy, bio.groundTop, bio.groundBottom);

  COLORREF mark = Blend(bio.groundTop, RGB(255, 210, 90), 0.35f);
  for (float x = -groundOffset; x < W; x += 40) {
    LineC(dc, x, gy + 16, x + 18, gy + 16, mark, 3);
  }
  COLORREF dot = Blend(bio.groundTop, RGB(255, 210, 90), 0.5f);
  for (int i = 0; i < 40; i++) {
    float sx = fmodf(i * 97.3f - groundOffset * 2, (float)W);
    if (sx < 0) sx += W;
    float sy = gy + 8 + fmodf(i * 53.7f, std::max(10.0f, H - gy - 12));
    FillRectC(dc, sx, sy, 2, 2, dot);
  }
}

void DrawChase(HDC dc) {
  if (state != 1 || g_mode != 2) return;
  float x = boy.x - g_chaseGap;
  if (x < -80) return;
  int w = (int)std::max(0.0f, std::min(x, (float)W));
  GradientRect(dc, 0, 0, w, H, RGB(36, 16, 28), RGB(74, 32, 16));
  for (float y = -20; y < H + 20; y += 26) {
    float off = sinf(y * 0.05f + t * 0.3f) * 8;
    FillEllipseC(dc, x + off, y, 26, 18, RGB(74, 32, 16));
  }
}

void DrawBoss(HDC dc) {
  if (state != 1 || !g_boss) return;
  float x = boy.x - g_bossGap;
  if (x < -220) return;
  float r = 95 + 8 * sinf(t * 0.03f);
  float cy = GroundY() - r;

  FillEllipseC(dc, x, GroundY() + 3, r, 12, RGB(60, 32, 12));
  FillEllipseC(dc, x, cy, r + 4, r + 4, RGB(62, 50, 40));
  FillEllipseC(dc, x, cy, r, r, RGB(110, 92, 74));
  FillEllipseC(dc, x - r * 0.3f, cy - r * 0.3f, r * 0.55f, r * 0.55f, RGB(140, 118, 94));

  float a = t * 0.04f;
  LineC(dc, x - cosf(a) * r * 0.8f, cy - sinf(a) * r * 0.8f, x + cosf(a) * r * 0.8f,
        cy + sinf(a) * r * 0.8f, RGB(74, 60, 48), 3);
  LineC(dc, x - cosf(a + 1.6f) * r * 0.7f, cy - sinf(a + 1.6f) * r * 0.7f,
        x + cosf(a + 1.6f) * r * 0.7f, cy + sinf(a + 1.6f) * r * 0.7f, RGB(74, 60, 48), 3);
}

void DrawWeather(HDC dc, const Biome& bio, float gy) {
  if (g_weather == 1) {
    /* звёздный дождь: яркие головы с хвостом */
    for (int i = 0; i < 12; i++) {
      float sx = fmodf(i * 137.0f + t * (2.5f + (i % 3) * 0.8f), (float)W);
      float sy = fmodf(i * 91.0f + t * (5.0f + (i % 4) * 1.2f), gy);
      float br = 0.35f + 0.65f * ((i % 4) / 3.0f);
      COLORREF c = Blend(bio.skyMid, Blend(bio.star, RGB(255, 255, 255), 0.4f), br);
      LineC(dc, sx, sy, sx - 14, sy - 9, c, 1 + (i % 3));
      FillEllipseC(dc, sx, sy, 1.2f + (i % 3) * 0.5f, 1.2f + (i % 3) * 0.5f, c);
    }
  } else if (g_weather == 2) {
    /* туман: мягкие полупрозрачные полосы вместо плотных облаков */
    for (int i = 0; i < 4; i++) {
      float fx = fmodf(i * 317.0f + t * (0.4f + i * 0.1f), (float)W + 360) - 180;
      int bx = (int)fx - 180;
      int byy = (int)(gy - 34 - i * 10);
      FillRectAlpha(dc, bx, byy, 360, 8, RGB(205, 212, 225), 0.05f);
      FillRectAlpha(dc, bx, byy + 8, 360, 10, RGB(205, 212, 225), 0.08f);
      FillRectAlpha(dc, bx, byy + 18, 360, 8, RGB(205, 212, 225), 0.05f);
    }
  } else if (g_weather == 3) {
    /* пыль */
    COLORREF c = Blend(bio.skyTop, RGB(235, 205, 150), 0.55f);
    for (int i = 0; i < 30; i++) {
      float sx = fmodf(i * 97.3f - t * 8.0f, (float)W);
      if (sx < 0) sx += W;
      float sy = fmodf(i * 53.7f + t * 1.5f, gy);
      FillEllipseC(dc, sx, sy, 1.5f, 1.5f, c);
    }
  } else if (g_weather == 4) {
    /* снег */
    COLORREF c = Blend(bio.skyTop, RGB(255, 255, 255), 0.8f);
    for (int i = 0; i < 40; i++) {
      float sx = fmodf(i * 73.1f - t * (1.5f + (i % 3)) + sinf(t * 0.05f + i) * 8, (float)W);
      if (sx < 0) sx += W;
      float sy = fmodf(i * 47.3f + t * (2.0f + (i % 4)), gy);
      FillEllipseC(dc, sx, sy, 1.8f, 1.8f, c);
    }
  } else if (g_weather == 5) {
    /* кристальный блеск */
    COLORREF c = Blend(bio.skyTop, RGB(200, 255, 240), 0.85f);
    for (int i = 0; i < 24; i++) {
      float sx = fmodf(i * 113.7f + sinf(t * 0.02f + i) * 40.0f, (float)W);
      if (sx < 0) sx += W;
      float sy = fmodf(i * 67.1f + t * 0.4f, gy);
      float tw = 0.5f + 0.5f * sinf(t * 0.1f + i * 1.7f);
      FillEllipseC(dc, sx, sy, 1.0f + tw * 2.0f, 1.0f + tw * 2.0f, c);
    }
  }
}

void DrawLeg(HDC dc, float ox, float oy, float s, COLORREF color) {
  float hipX = ox - 2;
  float hipY = oy - 20;
  float footX = ox - 2 + s * 13;
  float footY = oy - 2;
  float kneeX = ox - 2 + s * 7 + 3;
  float kneeY = oy - 11 + fabsf(s) * 2;
  LineC(dc, hipX, hipY, kneeX, kneeY, color, 6, true);
  LineC(dc, kneeX, kneeY, footX, footY, color, 6, true);
  FillEllipseC(dc, footX + 3, footY, 6, 3, RGB(26, 34, 51));
}

void DrawArm(HDC dc, float ox, float oy, float s, COLORREF color) {
  float shX = ox + 2;
  float shY = oy - 42;
  float elbowX = ox + 2 + 4 + s * 4;
  float elbowY = oy - 33;
  float handX = ox + 2 + 2 - s * 8;
  float handY = oy - 24;
  LineC(dc, shX, shY, elbowX, elbowY, color, 4, true);
  LineC(dc, elbowX, elbowY, handX, handY, color, 4, true);
}

void DrawBoySide(HDC dc) {
  float gy = GroundY();
  float by = gy - boy.jumpY;
  const Skin& sk = g_skins[g_skinSel];

  float sh = std::max(0.25f, 1 - boy.jumpY / 160);
  FillEllipseC(dc, boy.x, gy + 3, 22 * sh + 6, 5, RGB(60, 32, 12));

  /* радужный шлейф за полный набор достижений */
  if (g_achMask == (1 << ACH_COUNT) - 1) {
    const COLORREF rc[6] = {RGB(255, 90, 90),  RGB(255, 180, 60), RGB(255, 240, 90),
                            RGB(120, 230, 120), RGB(90, 170, 255), RGB(210, 120, 255)};
    for (int i = 0; i < 6; i++) {
      float tx = boy.x - 30 - i * 9;
      float ty = by - 24 + sinf(t * 0.1f + i * 0.7f) * 8;
      FillEllipseC(dc, tx, ty, 3.2f, 3.2f, rc[i]);
    }
  }

  if (boy.invuln > 0 && ((int)(t / 4) % 2 == 0)) return;

  if (g_boost > 0) {
    float flick = 0.7f + 0.3f * sinf(t * 0.9f);
    FillEllipseC(dc, boy.x - 26, by - 8, 15 * flick, 8 * flick, RGB(255, 140, 40));
    FillEllipseC(dc, boy.x - 20, by - 8, 9 * flick, 5 * flick, RGB(255, 224, 96));
  }

  bool duck = IsDucking();
  if (duck) {
    SetGraphicsMode(dc, GM_ADVANCED);
    XFORM xf = {1.1f, 0, 0, 0.58f, 0, gy * 0.42f};
    SetWorldTransform(dc, &xf);
  }

  float ph = boy.phase * 6;
  float legA = sinf(ph);
  float legB = sinf(ph + PI_F);
  float bob = fabsf(cosf(ph)) * 2.5f;
  float bx = boy.x;
  float byy = by - bob;

  DrawLeg(dc, bx, byy, legB, RGB(34, 48, 74));
  DrawArm(dc, bx, byy, -legB, RGB(215, 154, 112));

  /* чапан */
  POINT torso[6] = {
      {(LONG)(bx - 8), (LONG)(byy - 46)}, {(LONG)(bx - 11), (LONG)(byy - 32)},
      {(LONG)(bx - 7), (LONG)(byy - 18)}, {(LONG)(bx + 7), (LONG)(byy - 18)},
      {(LONG)(bx + 11), (LONG)(byy - 32)}, {(LONG)(bx + 8), (LONG)(byy - 46)},
  };
  HGDIOBJ oldBr = SelectObject(dc, GetBrush(sk.robe));
  HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  Polygon(dc, torso, 6);
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);

  LineC(dc, bx - 8, byy - 26, bx + 8, byy - 25, sk.accent, 3);
  LineC(dc, bx - 1, byy - 46, bx, byy - 19, sk.accent, 2);

  DrawLeg(dc, bx, byy, legA, RGB(44, 58, 85));
  DrawArm(dc, bx, byy, legA, RGB(232, 168, 124));

  /* голова */
  LineC(dc, bx + 1, byy - 46, bx + 2, byy - 50, RGB(240, 185, 142), 5, true);
  FillEllipseC(dc, bx + 2.5f, byy - 59, 10.5f, 8.5f, RGB(35, 26, 20));
  FillEllipseC(dc, bx + 3, byy - 56, 10.5f, 10.5f, RGB(240, 185, 142));
  FillEllipseC(dc, bx + 2, byy - 63, 11, 6.5f, sk.turban);
  FillEllipseC(dc, bx + 2, byy - 60.5f, 11, 2.5f, sk.turban);
  FillEllipseC(dc, bx - 2, byy - 65.5f, 1.3f, 1.3f, RGB(243, 233, 210));
  FillEllipseC(dc, bx + 4, byy - 67, 1.3f, 1.3f, RGB(243, 233, 210));
  FillEllipseC(dc, bx + 9, byy - 57, 1.5f, 1.5f, RGB(43, 26, 18));

  {
    POINT smile[5];
    for (int i = 0; i < 5; i++) {
      float a = (0.15f + 0.7f * i / 4.0f) * PI_F;
      smile[i] = {(LONG)(bx + 8 + 3.2f * cosf(a)), (LONG)(byy - 53 + 3.2f * sinf(a))};
    }
    HGDIOBJ old = SelectObject(dc, GetPen(RGB(138, 74, 42), 2, true));
    Polyline(dc, smile, 5);
    SelectObject(dc, old);
  }

  FillEllipseC(dc, bx + 9.5f, byy - 53, 2, 2, RGB(225, 150, 125));

  if (duck) {
    XFORM id = {1, 0, 0, 1, 0, 0};
    SetWorldTransform(dc, &id);
    SetGraphicsMode(dc, GM_COMPATIBLE);
  }
}

void DrawCoin(HDC dc, const Coin& c, float gy) {
  float y = gy - c.h;

  if (c.bar) {
    float w = 34;
    float h = 17;
    FillRoundRect(dc, c.x - w / 2 - 3, y - h / 2 - 3, w + 6, h + 6, 8, RGB(90, 65, 10));
    FillRoundRect(dc, c.x - w / 2, y - h / 2, w, h, 5, RGB(184, 134, 11));
    FillRoundRect(dc, c.x - w / 2 + 2, y - h / 2 + 2, w - 4, h - 6, 4, RGB(245, 197, 24));
    FillRoundRect(dc, c.x - w / 2 + 5, y - h / 2 + 4, w - 14, 4, 2, RGB(255, 240, 160));
    DrawTextIn(dc, L"GOLD", (int)(c.x - w / 2), (int)(y - 4), (int)w, 10, 9, true, RGB(122, 90, 8),
               DT_CENTER | DT_VCENTER);
  } else if (c.gem) {
    /* самоцвет: +10 золота */
    float s = 1 + 0.12f * sinf(c.rot * 2);
    POINT d[4] = {{(LONG)c.x, (LONG)(y - 14 * s)},
                  {(LONG)(c.x + 10 * s), (LONG)y},
                  {(LONG)c.x, (LONG)(y + 14 * s)},
                  {(LONG)(c.x - 10 * s), (LONG)y}};
    HGDIOBJ oldBr = SelectObject(dc, GetBrush(RGB(120, 230, 255)));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    Polygon(dc, d, 4);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBr);
    POINT d2[4] = {{(LONG)c.x, (LONG)(y - 7 * s)},
                   {(LONG)(c.x + 5 * s), (LONG)y},
                   {(LONG)c.x, (LONG)(y + 7 * s)},
                   {(LONG)(c.x - 5 * s), (LONG)y}};
    oldBr = SelectObject(dc, GetBrush(RGB(220, 250, 255)));
    oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    Polygon(dc, d2, 4);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBr);
  } else {
    float squash = 0.35f + 0.65f * fabsf(cosf(c.rot));
    FillEllipseC(dc, c.x, y, 13.5f * squash + 1.5f, 13.5f, RGB(120, 85, 20));
    FillEllipseC(dc, c.x, y, 11 * squash, 11, RGB(201, 138, 18));
    FillEllipseC(dc, c.x, y, 8.6f * squash, 8.6f, RGB(255, 217, 74));
    FillEllipseC(dc, c.x - 2.4f * squash, y - 2.4f, std::max(1.0f, 2.4f * squash), 3,
                 RGB(255, 242, 176));
  }
}

void DrawBird(HDC dc, const Rock& r, float gy) {
  float cx = r.x + r.w * 0.5f;
  float cy = gy - (r.bottom + r.h) * 0.5f + sinf(t * 0.25f) * 2;
  float w = r.w;
  float flap = sinf(t * 0.55f);

  /* хвост */
  POINT tail[3] = {
      {(LONG)(cx + w * 0.35f), (LONG)(cy - 6)},
      {(LONG)(cx + w * 0.62f), (LONG)(cy - 2)},
      {(LONG)(cx + w * 0.35f), (LONG)(cy + 6)},
  };
  HGDIOBJ oldBr = SelectObject(dc, GetBrush(RGB(110, 44, 40)));
  HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  Polygon(dc, tail, 3);
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);

  /* тело и брюшко */
  FillEllipseC(dc, cx, cy, w * 0.42f, 11, RGB(139, 58, 48));
  FillEllipseC(dc, cx, cy + 3, w * 0.32f, 6, RGB(190, 120, 80));

  /* крыло машет вверх-вниз */
  POINT wing[3] = {
      {(LONG)(cx + 4), (LONG)(cy - 4)},
      {(LONG)(cx + w * 0.3f), (LONG)(cy - 12 - 12 * flap)},
      {(LONG)(cx - 8), (LONG)(cy + 1)},
  };
  oldBr = SelectObject(dc, GetBrush(RGB(168, 74, 58)));
  oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  Polygon(dc, wing, 3);
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);

  /* голова */
  FillEllipseC(dc, cx - w * 0.4f, cy - 6, 8.5f, 8.5f, RGB(150, 66, 54));

  /* клюв */
  POINT beak[3] = {
      {(LONG)(cx - w * 0.4f - 6), (LONG)(cy - 9)},
      {(LONG)(cx - w * 0.4f - 16), (LONG)(cy - 5)},
      {(LONG)(cx - w * 0.4f - 6), (LONG)(cy - 1)},
  };
  oldBr = SelectObject(dc, GetBrush(RGB(245, 197, 24)));
  oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  Polygon(dc, beak, 3);
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);

  /* глаз */
  FillEllipseC(dc, cx - w * 0.4f - 3, cy - 8, 2.6f, 2.6f, RGB(255, 255, 255));
  FillEllipseC(dc, cx - w * 0.4f - 3.7f, cy - 8, 1.3f, 1.3f, RGB(30, 20, 15));
}

void DrawRock(HDC dc, const Rock& r, float gy) {
  float base = gy - r.bottom;
  float top = gy - r.h;
  float hh = base - top;

  COLORREF body = RGB(107, 90, 74);
  COLORREF light = RGB(138, 116, 96);

  POINT pts[5] = {
      {(LONG)r.x, (LONG)base},
      {(LONG)(r.x + r.w * 0.1f), (LONG)(base - hh * 0.9f)},
      {(LONG)(r.x + r.w * 0.45f), (LONG)top},
      {(LONG)(r.x + r.w * 0.85f), (LONG)(base - hh * 0.95f)},
      {(LONG)(r.x + r.w), (LONG)base},
  };
  HGDIOBJ oldBr = SelectObject(dc, GetBrush(body));
  HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  Polygon(dc, pts, 5);
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);

  POINT hi[4] = {
      {(LONG)(r.x + r.w * 0.25f), (LONG)(base - hh * 0.55f)},
      {(LONG)(r.x + r.w * 0.45f), (LONG)(base - hh * 0.95f)},
      {(LONG)(r.x + r.w * 0.7f), (LONG)(base - hh * 0.6f)},
      {(LONG)(r.x + r.w * 0.5f), (LONG)(base - hh * 0.35f)},
  };
  oldBr = SelectObject(dc, GetBrush(light));
  oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  Polygon(dc, hi, 4);
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);
}

void DrawPit(HDC dc, const Rock& r, float gy) {
  float x = r.x;
  float w = r.w;
  FillRoundRect(dc, x, gy - 3, w, 26, 10, RGB(24, 12, 6));
  FillRoundRect(dc, x + 4, gy + 1, w - 8, 18, 8, RGB(8, 4, 2));
  FillEllipseC(dc, x + w * 0.5f, gy + 18, w * 0.40f, 9, RGB(4, 2, 1));
  LineC(dc, x + 3, gy + 1, x + w - 3, gy + 1, RGB(150, 108, 58), 2);
  FillRectC(dc, x + w * 0.2f, gy + 6, 3, 6, RGB(60, 34, 16));
  FillRectC(dc, x + w * 0.7f, gy + 4, 4, 8, RGB(60, 34, 16));
}

void DrawCactus(HDC dc, const Rock& r, float gy) {
  float cx = r.x + r.w * 0.5f;
  float h = r.h;
  COLORREF body = RGB(52, 120, 72);
  COLORREF light = RGB(84, 160, 96);

  FillRoundRect(dc, cx - 7, gy - h, 14, h, 7, body);
  FillRoundRect(dc, cx - 3, gy - h + 5, 5, h - 12, 2.5f, light);

  /* левая рука */
  FillRoundRect(dc, cx - 18, gy - h * 0.62f, 12, 8, 4, body);
  FillRoundRect(dc, cx - 18, gy - h * 0.62f - 14, 8, 20, 4, body);
  /* правая рука */
  FillRoundRect(dc, cx + 6, gy - h * 0.48f, 12, 8, 4, body);
  FillRoundRect(dc, cx + 10, gy - h * 0.48f - 10, 8, 16, 4, body);

  /* колючки */
  LineC(dc, cx, gy - h + 6, cx - 5, gy - h + 1, RGB(210, 230, 170), 1);
  LineC(dc, cx + 2, gy - h + 10, cx + 7, gy - h + 6, RGB(210, 230, 170), 1);
}

void DrawSnake(HDC dc, const Rock& r, float gy) {
  POINT pts[6];
  for (int i = 0; i < 6; i++) {
    float px = r.x + r.w * i / 5.0f;
    float py = gy - 6 - sinf(i * 1.5f + t * 0.12f) * 4;
    pts[i] = {(LONG)px, (LONG)py};
  }
  HGDIOBJ old = SelectObject(dc, GetPen(RGB(84, 146, 60), 7, true));
  Polyline(dc, pts, 6);
  SelectObject(dc, old);

  /* голова и язычок */
  FillEllipseC(dc, r.x + r.w, gy - 8, 7, 6, RGB(104, 166, 70));
  FillEllipseC(dc, r.x + r.w + 3, gy - 10, 1.7f, 1.7f, RGB(20, 20, 10));
  LineC(dc, r.x + r.w + 7, gy - 7, r.x + r.w + 12, gy - 6, RGB(200, 40, 40), 1);
}

void DrawRoller(HDC dc, const Rock& r, float gy) {
  float cx = r.x + r.w * 0.5f;
  float rr = r.w * 0.5f;
  float cy = gy - rr;
  FillEllipseC(dc, cx, cy, rr + 2, rr + 2, RGB(62, 50, 40));
  FillEllipseC(dc, cx, cy, rr, rr, RGB(110, 92, 74));
  FillEllipseC(dc, cx - rr * 0.25f, cy - rr * 0.3f, rr * 0.55f, rr * 0.55f, RGB(140, 118, 94));

  float a = r.x * 0.05f;
  LineC(dc, cx - cosf(a) * rr * 0.8f, cy - sinf(a) * rr * 0.8f, cx + cosf(a) * rr * 0.8f,
        cy + sinf(a) * rr * 0.8f, RGB(74, 60, 48), 2);
  LineC(dc, cx - cosf(a + 1.6f) * rr * 0.8f, cy - sinf(a + 1.6f) * rr * 0.8f,
        cx + cosf(a + 1.6f) * rr * 0.8f, cy + sinf(a + 1.6f) * rr * 0.8f, RGB(74, 60, 48), 2);
}

void DrawHud(HDC dc) {
  DrawTextIn(dc, L"Золото: " + std::to_wstring(score) + (g_recordPassed ? L" \u2605" : L""), 20, 18, 320, 32, 22, true,
             RGB(255, 217, 74), DT_LEFT | DT_VCENTER);
  DrawTextIn(dc, L"Темп \u00d7" + Format1(worldSpeed / 6) + L" \u00b7 " +
                     std::to_wstring(GoldPerMinute()) + L" зл/мин",
             20, 44, 320, 22, 13, false, RGB(205, 185, 135), DT_LEFT | DT_VCENTER);

  DrawTextIn(dc, L"Метров: " + std::to_wstring(g_meters) + L" · рекорд " +
                     std::to_wstring(bestMeters),
             20, 66, 320, 20, 13, false, RGB(205, 185, 135), DT_LEFT | DT_VCENTER);

  int infoY = 88;
  if (state == 1 && g_boss) {
    DrawTextIn(dc, L"БОСС: гигантский валун! " + Format1(std::max(0.0f, g_bossTime) / 60.0f) + L" с",
               20, infoY, 340, 20, 14, true, RGB(255, 90, 80), DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (state == 1 && g_mode == 2) {
    COLORREF cc = g_chaseGap < 180 ? RGB(255, 90, 80) : RGB(230, 200, 140);
    DrawTextIn(dc, L"Погоня: отрыв " + std::to_wstring((int)(g_chaseGap / 40)) + L" м", 20,
               infoY, 240, 20, 13, true, cc, DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (state == 1 && g_petOwned && g_petChain >= 3) {
    DrawTextIn(dc, L"Питомец: серия " + std::to_wstring(g_petChain) + L"/10", 20, infoY, 240, 20,
               13, true, RGB(255, 220, 120), DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (state == 1 && g_caveCleans > 0) {
    DrawTextIn(dc, L"Пещера: " + std::to_wstring(g_caveCleans) + L" чистых", 20, infoY, 240, 20,
               13, true, RGB(200, 255, 240), DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (state == 1 && g_petOwned && g_petGoldTime > 0) {
    DrawTextIn(dc, L"Золотой питомец " + Format1(g_petGoldTime / 60.0f) + L" с", 20, infoY, 240,
               20, 13, true, RGB(255, 235, 110), DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (state == 1 && g_weather == 2) {
    DrawTextIn(dc, L"Туман: награда \u00d72", 20, infoY, 240, 20, 13, true, RGB(210, 218, 230),
               DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (g_boost > 0) {
    DrawTextIn(dc, L"Ускорение " + Format1(g_boost / 60.0f) + L" с", 20, infoY, 240, 20, 13,
               true, RGB(255, 160, 60), DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (g_magnetTimer > 0) {
    DrawTextIn(dc, L"Магнит " + Format1(g_magnetTimer / 60.0f) + L" с", 20, infoY, 240, 20, 13,
               true, RGB(230, 140, 140), DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (g_featherTime > 0) {
    DrawTextIn(dc, L"Двойной прыжок " + Format1(g_featherTime / 60.0f) + L" с", 20, infoY, 240, 20,
               13, true, RGB(207, 230, 255), DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (g_goldX2 > 0) {
    DrawTextIn(dc, L"\u00d72 золото " + Format1(g_goldX2 / 60.0f) + L" с", 20, infoY, 240, 20,
               13, true, RGB(255, 217, 74), DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (g_timeWarp > 0) {
    DrawTextIn(dc, L"Замедление " + Format1(g_timeWarp / 60.0f) + L" с", 20, infoY, 240, 20, 13,
               true, RGB(150, 200, 255), DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (boy.invuln > 0) {
    DrawTextIn(dc, L"Неуязвимость " + Format1(boy.invuln / 60.0f) + L" с", 20, infoY, 240, 20,
               13, true, RGB(255, 230, 120), DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (g_combo >= 2) {
    int mult = std::min(5, 1 + g_combo / 8);
    DrawTextIn(dc, L"Комбо \u00d7" + std::to_wstring(mult) + L" (" +
                       std::to_wstring(g_combo) + L")",
               20, infoY, 240, 20, 13, true, RGB(255, 180, 60), DT_LEFT | DT_VCENTER);
    infoY += 20;
  }
  if (state == 1 && g_gemStreak >= 2) {
    DrawTextIn(dc, L"Кристальная серия " + std::to_wstring(g_gemStreak) + L"/5", 20, infoY, 240,
               20, 13, true, RGB(140, 230, 255), DT_LEFT | DT_VCENTER);
    infoY += 20;
  }

  int maxLives = 3 + g_permHeart;
  for (int i = 0; i < maxLives; i++) {
    int x = W - 20 - i * 28;
    COLORREF c = i < lives ? RGB(255, 84, 104) : RGB(66, 54, 74);
    DrawTextIn(dc, L"\u2665", x - 28, 18, 28, 32, 24, false, c, DT_CENTER | DT_VCENTER);
  }

  /* баннер активного события */
  if (state == 1 && EventActive()) {
    const GameEvent& ev = g_events[g_event];
    int bw = std::min(420, std::max(240, W - 400));
    int bx = (W - bw) / 2;
    int by = 16;

    FillRoundRect(dc, (float)bx, (float)by, (float)bw, 54, 12, RGB(16, 10, 34));
    HGDIOBJ oldPen = SelectObject(dc, GetPen(ev.color, 2, false));
    HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, bx, by, bx + bw, by + 54, 24, 24);
    SelectObject(dc, oldBr);
    SelectObject(dc, oldPen);

    DrawTextIn(dc, ev.name, bx + 14, by + 2, bw - 110, 26, 18, true, ev.color,
               DT_LEFT | DT_VCENTER);
    DrawTextIn(dc, Format1(g_eventTime / 60.0f) + L" с", bx + bw - 96, by + 2, 82, 26, 14,
               false, RGB(220, 210, 235), DT_RIGHT | DT_VCENTER);
    DrawTextIn(dc, ev.desc, bx + 14, by + 26, bw - 28, 20, 13, false, RGB(220, 210, 235),
               DT_LEFT | DT_VCENTER);

    float frac = std::clamp(g_eventTime / ev.duration, 0.0f, 1.0f);
    FillRoundRect(dc, (float)(bx + 14), (float)(by + 46), (float)((bw - 28) * frac), 4, 2,
                  ev.color);
  } else if (state == 1 && g_eventCooldown < 120) {
    /* предупреждение о скором событии */
    COLORREF wc = Blend(RGB(150, 130, 90), RGB(255, 233, 184), 0.5f + 0.5f * sinf(t * 0.3f));
    DrawTextIn(dc, L"Скоро событие! " + std::to_wstring((int)ceilf(g_eventCooldown / 60.0f)) + L" с",
               0, 18, W, 24, 15, true, wc, DT_CENTER | DT_VCENTER);
  }

  /* название биома при смене */
  if (state == 1 && g_biomeBanner > 0) {
    float a = std::min(1.0f, g_biomeBanner / 40.0f);
    COLORREF c = Blend(g_biomes[g_biome].groundBottom, RGB(255, 230, 170), a);
    DrawTextIn(dc, std::wstring(g_biomes[g_biome].name) + L" · " + g_weatherNames[g_weather], 0,
               H - 70, W, 28, 20, true, c, DT_CENTER | DT_VCENTER);
  }

  /* миссии ежедневного забега */
  if (state == 1 && g_daily) {
    std::wstring s = L"Миссии дня: " + std::to_wstring(score) + L"/" +
                     std::to_wstring(DailyGoldGoal()) + L" · " +
                     std::to_wstring(g_meters) + L"/" + std::to_wstring(DailyMetersGoal()) +
                     L" м · комбо " + std::to_wstring(g_bestComboRun) + L"/" +
                     std::to_wstring(DailyComboGoal()) + L" · серия " +
                     std::to_wstring(g_streak);
    DrawTextIn(dc, s, 20, H - 96, W - 40, 20, 13, false, RGB(230, 210, 160),
               DT_LEFT | DT_VCENTER);
  }
  if (g_missionToastTime > 0) {
    DrawTextIn(dc, g_missionToast, 0, 76, W, 24, 16, true, RGB(120, 220, 140),
               DT_CENTER | DT_VCENTER);
  }
}

void DrawItemIcon(HDC dc, int idx, float cx, float cy) {
  if (idx == 0) {
    /* баночка с газировкой */
    FillRoundRect(dc, cx - 9, cy - 15, 18, 30, 6, RGB(200, 205, 215));
    FillRoundRect(dc, cx - 9, cy - 6, 18, 8, 2, RGB(255, 217, 74));
    FillRoundRect(dc, cx - 5, cy - 12, 3, 18, 1.5f, RGB(240, 244, 250));
    FillEllipseC(dc, cx, cy - 15, 8, 2.5f, RGB(160, 165, 175));
  } else if (idx == 1) {
    /* мыльный пузырь */
    HGDIOBJ old = SelectObject(dc, GetPen(RGB(160, 220, 255), 2, false));
    HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, (int)(cx - 14), (int)(cy - 14), (int)(cx + 14), (int)(cy + 14));
    SelectObject(dc, oldBr);
    SelectObject(dc, old);
    FillEllipseC(dc, cx - 5, cy - 6, 3, 4, RGB(210, 240, 255));
  } else if (idx == 2) {
    /* скрепка */
    HGDIOBJ old = SelectObject(dc, GetPen(RGB(190, 195, 205), 3, true));
    HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, (int)(cx - 10), (int)(cy - 14), (int)(cx + 8), (int)(cy + 14), 14, 14);
    RoundRect(dc, (int)(cx - 4), (int)(cy - 8), (int)(cx + 14), (int)(cy + 8), 12, 12);
    SelectObject(dc, oldBr);
    SelectObject(dc, old);
  } else if (idx == 3) {
    /* порошок */
    POINT pouch[3] = {{(LONG)(cx - 10), (LONG)(cy - 12)},
                      {(LONG)(cx + 10), (LONG)(cy - 12)},
                      {(LONG)(cx), (LONG)(cy + 14)}};
    HGDIOBJ oldBr = SelectObject(dc, GetBrush(RGB(140, 90, 50)));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    Polygon(dc, pouch, 3);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBr);
    FillEllipseC(dc, cx, cy - 14, 6, 2.5f, RGB(110, 70, 40));
    FillEllipseC(dc, cx - 2, cy - 2, 1.6f, 1.6f, RGB(255, 220, 90));
    FillEllipseC(dc, cx + 4, cy + 4, 1.4f, 1.4f, RGB(255, 220, 90));
  } else if (idx == 4) {
    /* подушка */
    FillRoundRect(dc, cx - 14, cy - 9, 28, 18, 8, RGB(235, 225, 205));
    LineC(dc, cx - 8, cy + 6, cx + 8, cy - 6, RGB(200, 185, 160), 1);
    FillEllipseC(dc, cx - 12, cy - 7, 1.6f, 1.6f, RGB(200, 185, 160));
    FillEllipseC(dc, cx + 12, cy - 7, 1.6f, 1.6f, RGB(200, 185, 160));
    FillEllipseC(dc, cx - 12, cy + 7, 1.6f, 1.6f, RGB(200, 185, 160));
    FillEllipseC(dc, cx + 12, cy + 7, 1.6f, 1.6f, RGB(200, 185, 160));
  } else if (idx == 5) {
    /* сердце */
    FillEllipseC(dc, cx - 5, cy - 4, 6.5f, 6.5f, RGB(255, 84, 104));
    FillEllipseC(dc, cx + 5, cy - 4, 6.5f, 6.5f, RGB(255, 84, 104));
    POINT hp[3] = {{(LONG)(cx - 11), (LONG)(cy - 3)},
                   {(LONG)(cx + 11), (LONG)(cy - 3)},
                   {(LONG)(cx), (LONG)(cy + 14)}};
    HGDIOBJ oldBr = SelectObject(dc, GetBrush(RGB(255, 84, 104)));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    Polygon(dc, hp, 3);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBr);
    FillEllipseC(dc, cx - 4, cy - 6, 2, 2, RGB(255, 200, 210));
  } else {
    /* магнит */
    FillRoundRect(dc, cx - 11, cy - 12, 8, 16, 4, RGB(210, 60, 60));
    FillRoundRect(dc, cx + 3, cy - 12, 8, 16, 4, RGB(210, 60, 60));
    FillRoundRect(dc, cx - 11, cy - 2, 22, 10, 5, RGB(210, 60, 60));
    FillRoundRect(dc, cx - 11, cy - 14, 8, 6, 3, RGB(200, 205, 215));
    FillRoundRect(dc, cx + 3, cy - 14, 8, 6, 3, RGB(200, 205, 215));
  }
}

void DrawStalagmite(HDC dc, const Rock& r, float gy) {
  float topY = gy - r.h;
  POINT pts[3] = {{(LONG)r.x, (LONG)gy},
                  {(LONG)(r.x + r.w), (LONG)gy},
                  {(LONG)(r.x + r.w * 0.5f), (LONG)topY}};
  HGDIOBJ oldBr = SelectObject(dc, GetBrush(RGB(70, 54, 110)));
  HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  Polygon(dc, pts, 3);
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);

  LineC(dc, r.x + r.w * 0.5f, topY, r.x + r.w * 0.62f, gy, RGB(150, 130, 200), 2);
  FillEllipseC(dc, r.x + r.w * 0.5f, topY, 3, 3, RGB(200, 255, 240));
}

/* летучая мышь с машущими крыльями */
void DrawBat(HDC dc, const Rock& r, float gy) {
  float cx = r.x + r.w / 2;
  float y = gy - r.bottom - 12;
  float flap = sinf(t * 0.5f) * 8;
  COLORREF body = r.gold ? RGB(201, 138, 18) : RGB(42, 28, 58);
  COLORREF eye = r.gold ? RGB(255, 217, 74) : RGB(255, 106, 106);
  HGDIOBJ ob = SelectObject(dc, GetBrush(body));
  HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
  POINT wl[3] = {{(LONG)cx, (LONG)y},
                {(LONG)(cx - 24), (LONG)(y + 2 + flap)},
                {(LONG)(cx - 14), (LONG)(y + 4)}};
  Polygon(dc, wl, 3);
  POINT wr[3] = {{(LONG)cx, (LONG)y},
                {(LONG)(cx + 24), (LONG)(y + 2 + flap)},
                {(LONG)(cx + 14), (LONG)(y + 4)}};
  Polygon(dc, wr, 3);
  SelectObject(dc, op);
  SelectObject(dc, ob);
  FillEllipseC(dc, cx, y, 8, 6, body);
  FillEllipseC(dc, cx - 3, y - 1, 1.5f, 1.5f, eye);
  FillEllipseC(dc, cx + 3, y - 1, 1.5f, 1.5f, eye);
}

void DrawStalactite(HDC dc, const Rock& r, float gy) {
  float tipY = gy - r.bottom;
  float topY = gy - r.h;
  POINT pts[3] = {{(LONG)r.x, (LONG)topY},
                  {(LONG)(r.x + r.w), (LONG)topY},
                  {(LONG)(r.x + r.w * 0.5f), (LONG)tipY}};
  HGDIOBJ oldBr = SelectObject(dc, GetBrush(RGB(70, 54, 110)));
  HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  Polygon(dc, pts, 3);
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);

  LineC(dc, r.x + r.w * 0.5f, tipY, r.x + r.w * 0.38f, topY, RGB(150, 130, 200), 2);
  FillEllipseC(dc, r.x + r.w * 0.5f, tipY, 3, 3, RGB(200, 255, 240));
}

void DrawPickup(HDC dc, const Pickup& p, float gy) {
  float y = gy - p.h + sinf(t * 0.08f + p.x * 0.02f) * 5;
  float pulse = 1 + 0.12f * sinf(t * 0.2f);
  COLORREF col = p.type == 0 ? RGB(150, 220, 255)
                            : (p.type == 1 ? RGB(255, 170, 170) : RGB(255, 217, 74));

  HGDIOBJ old = SelectObject(dc, GetPen(col, 2, false));
  HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
  Ellipse(dc, (int)(p.x - 21 * pulse), (int)(y - 21 * pulse), (int)(p.x + 21 * pulse),
          (int)(y + 21 * pulse));
  SelectObject(dc, oldBr);
  SelectObject(dc, old);

  if (p.type == 0) {
    DrawItemIcon(dc, 1, p.x, y);
  } else if (p.type == 1) {
    DrawItemIcon(dc, 2, p.x, y);
  } else if (p.type == 2) {
    FillEllipseC(dc, p.x, y, 11, 11, RGB(201, 138, 18));
    FillEllipseC(dc, p.x, y, 8.6f, 8.6f, RGB(255, 217, 74));
    DrawTextIn(dc, L"\u00d72", (int)p.x - 12, (int)y - 9, 24, 18, 12, true, RGB(120, 85, 20),
               DT_CENTER | DT_VCENTER);
  } else if (p.type == 3) {
    /* звезда неуязвимости */
    POINT sp[10];
    for (int i = 0; i < 10; i++) {
      float a = -PI_F / 2 + i * PI_F / 5;
      float rad = (i % 2 == 0) ? 14.0f : 6.0f;
      sp[i] = {(LONG)(p.x + cosf(a) * rad), (LONG)(y + sinf(a) * rad)};
    }
    HGDIOBJ oldBr = SelectObject(dc, GetBrush(RGB(255, 230, 120)));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    Polygon(dc, sp, 10);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBr);
    FillEllipseC(dc, p.x - 3, y - 3, 2.4f, 2.4f, RGB(255, 255, 230));
  } else if (p.type == 4) {
    /* часы: замедление мира */
    FillEllipseC(dc, p.x, y, 12, 12, RGB(90, 150, 220));
    FillEllipseC(dc, p.x, y, 9.5f, 9.5f, RGB(220, 240, 255));
    LineC(dc, p.x, y, p.x, y - 7, RGB(40, 60, 90), 2);
    LineC(dc, p.x, y, p.x + 5, y + 2, RGB(40, 60, 90), 2);
  } else if (p.type == 5) {
    /* сердце: +1 жизнь */
    DrawItemIcon(dc, 5, p.x, y);
  } else if (p.type == 6) {
    /* золотая жила */
    POINT hex[6];
    for (int pass = 0; pass < 2; pass++) {
      float rad = pass == 0 ? 14.0f : 9.0f;
      for (int i = 0; i < 6; i++) {
        float a = PI_F / 6 + i * PI_F / 3;
        hex[i] = {(LONG)(p.x + cosf(a) * rad), (LONG)(y + sinf(a) * rad)};
      }
      HGDIOBJ ob = SelectObject(dc, GetBrush(pass == 0 ? RGB(201, 138, 18) : RGB(255, 217, 74)));
      HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
      Polygon(dc, hex, 6);
      SelectObject(dc, op);
      SelectObject(dc, ob);
    }
    FillEllipseC(dc, p.x - 2, y - 3, 3, 3, RGB(255, 242, 176));
  } else {
    /* перо: двойной прыжок */
    HGDIOBJ ob = SelectObject(dc, GetBrush(RGB(232, 244, 255)));
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, (int)(p.x - 3), (int)(y - 13), (int)(p.x + 10), (int)(y + 10));
    SelectObject(dc, op);
    SelectObject(dc, ob);
    LineC(dc, p.x - 2, y + 10, p.x - 2, y - 10, RGB(154, 184, 216), 2);
  }
}

/* суммарная стоимость покупок, доступных на текущей странице магазина */
int AffordableTotal() {
  int sum = 0;
  if (g_shopPage == 0) {
    for (int i = 0; i < 7; i++) {
      bool maxed = (i == 5 && g_permHeart >= 3) || (i == 6 && g_permMagnet >= 1);
      if (!maxed && g_wallet >= g_items[i].price) sum += g_items[i].price;
    }
  } else if (g_shopPage == 1) {
    bool full = g_achMask == (1 << ACH_COUNT) - 1;
    for (int i = 0; i < SKIN_COUNT; i++) {
      bool owned = (g_skinOwned & (1 << i)) != 0 || (i == SKIN_COUNT - 1 && full);
      if (!owned && !(i == SKIN_COUNT - 1 && !full) && g_wallet >= g_skins[i].price) {
        sum += g_skins[i].price;
      }
    }
  } else {
    if (!g_petOwned && g_wallet >= 300) sum += 300;
    if (g_petOwned && g_petMagnetLvl < 3 && g_wallet >= 200) sum += 200;
    if (g_petOwned && g_petSkin < 2 && g_wallet >= 100) sum += 100;
  }
  return sum;
}

/* сколько покупок «новые» (доступны и ещё ни разу не куплены) на странице */
int ShopNewCountPage(int page) {
  int n = 0;
  if (page == 0) {
    for (int i = 0; i < 7; i++) {
      bool maxed = (i == 5 && g_permHeart >= 3) || (i == 6 && g_permMagnet >= 1);
      if (maxed || g_wallet < g_items[i].price) continue;
      if (i == 5 ? g_permHeart == 0 : (i == 6 ? g_permMagnet == 0 : g_stock[i] == 0)) n++;
    }
  } else if (page == 1) {
    bool full = g_achMask == (1 << ACH_COUNT) - 1;
    for (int i = 0; i < SKIN_COUNT; i++) {
      bool owned = (g_skinOwned & (1 << i)) != 0 || (i == SKIN_COUNT - 1 && full);
      if (!owned && !(i == SKIN_COUNT - 1 && !full) && g_wallet >= g_skins[i].price) n++;
    }
  } else {
    if (!g_petOwned && g_wallet >= 300) n++;
    if (g_petOwned && g_petMagnetLvl == 0 && g_wallet >= 200) n++;
    if (g_petOwned && g_petSkin == 0 && g_wallet >= 100) n++;
  }
  return n;
}

int ShopNewCount() {
  return ShopNewCountPage(0) + ShopNewCountPage(1) + ShopNewCountPage(2);
}

/* пульсирующая рамка вокруг кнопки магазина, пока есть новинки */
void DrawShopGlow(HDC dc, const RECT& r, int count) {
  if (count <= 0) return;
  float pulse = 0.5f + 0.5f * sinf(t * 0.12f);
  HGDIOBJ o = SelectObject(dc, GetPen(Blend(RGB(255, 200, 60), RGB(255, 245, 170), pulse), 2, false));
  HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, r.left - 3, r.top - 3, r.right + 3, r.bottom + 3, 26, 26);
  SelectObject(dc, ob);
  SelectObject(dc, o);
}

int AffordableAllTotal() {
  int save = g_shopPage;
  int total = 0;
  for (int p = 0; p < 3; p++) {
    g_shopPage = p;
    total += AffordableTotal();
  }
  g_shopPage = save;
  return total;
}

int MedalTier(int value, int t0, int t1, int t2) {
  return value >= t2 ? 3 : value >= t1 ? 2 : value >= t0 ? 1 : 0;
}

const COLORREF g_medalColors[4] = {RGB(60, 52, 72), RGB(199, 139, 74), RGB(200, 200, 208),
                                   RGB(255, 217, 74)};

void DrawOverlay(HDC dc) {
  if (state == 1) return;

  int pw = std::min(W - 40, 780);
  int ph = state == 4 ? std::min(H - 40, 552) : (state == 0 ? 384 : (state == 6 ? 420 : 360));
  int px = (W - pw) / 2;
  int py = (H - ph) / 2;

  g_settingsBtn = {0, 0, 0, 0};
  g_backBtn = {0, 0, 0, 0};
  g_pauseContinue = {0, 0, 0, 0};
  g_pauseMenu = {0, 0, 0, 0};
  g_pauseRestart = {0, 0, 0, 0};
  g_pauseSettings = {0, 0, 0, 0};
  g_sliderRect = {0, 0, 0, 0};
  g_shopBtn = {0, 0, 0, 0};
  g_recordsBtn = {0, 0, 0, 0};
  g_resetBtn = {0, 0, 0, 0};
  g_resetYes = {0, 0, 0, 0};
  g_resetNo = {0, 0, 0, 0};
  g_buyAllBtn = {0, 0, 0, 0};
  for (int i = 0; i < 5; i++) g_shopRows[i] = {0, 0, 0, 0};
  for (int i = 0; i < 3; i++) g_shopTabRects[i] = {0, 0, 0, 0};

  FillRoundRect(dc, (float)px, (float)py, (float)pw, (float)ph, 18, RGB(16, 10, 34));
  {
    HGDIOBJ oldPen = SelectObject(dc, GetPen(RGB(255, 200, 60), 2, false));
    HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, px, py, px + pw, py + ph, 36, 36);
    SelectObject(dc, oldBr);
    SelectObject(dc, oldPen);
  }

  /* уголки панели */
  {
    const COLORREF orn = RGB(255, 210, 90);
    for (int cx2 = 0; cx2 < 2; cx2++) {
      for (int cy2 = 0; cy2 < 2; cy2++) {
        float ox = cx2 ? px + pw - 18.0f : px + 18.0f;
        float oy = cy2 ? py + ph - 18.0f : py + 18.0f;
        POINT d[4] = {{(LONG)ox, (LONG)(oy - 5)},
                      {(LONG)(ox + 5), (LONG)oy},
                      {(LONG)ox, (LONG)(oy + 5)},
                      {(LONG)(ox - 5), (LONG)oy}};
        HGDIOBJ ob = SelectObject(dc, GetBrush(orn));
        HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
        Polygon(dc, d, 4);
        SelectObject(dc, op);
        SelectObject(dc, ob);
      }
    }
  }

  const COLORREF gold = RGB(255, 217, 74);
  const COLORREF cream = RGB(243, 233, 210);

  auto button = [&](int x, int y, int w, int h, const std::wstring& label) {
    RECT br = {x, y, x + w, y + h};
    bool hov = InRect(br, g_mouseX, g_mouseY);
    bool pressed = hov && g_pressFlash > 0;
    int oy = pressed ? 2 : 0;
    FillRoundRect(dc, (float)x, (float)(y + oy), (float)w, (float)h, 10,
                  pressed ? RGB(30, 20, 48) : (hov ? RGB(66, 48, 96) : RGB(40, 28, 60)));
    HGDIOBJ oldPen = SelectObject(dc, GetPen(hov ? RGB(255, 240, 150)
                                                : Blend(RGB(150, 115, 50), RGB(255, 200, 60),
                                                        0.5f + 0.5f * sinf(t * 0.08f)),
                                          2, false));
    HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, x, y + oy, x + w, y + oy + h, 20, 20);
    SelectObject(dc, oldBr);
    SelectObject(dc, oldPen);
    DrawTextIn(dc, label, x, y + oy, w, h, 17, true, gold, DT_CENTER | DT_VCENTER);
    RECT r = {x, y, x + w, y + h};
    return r;
  };

  if (state == 0) {
    DrawTextIn(dc, L"Золотая погоня", px, py + 30, pw, 60, 46, true,
               Blend(RGB(190, 140, 30), gold, 0.6f + 0.4f * sinf(t * 0.05f)),
               DT_CENTER | DT_VCENTER);

    /* живые украшения меню: монеты */
    for (int i = 0; i < 3; i++) {
      float bob = sinf(t * 0.05f + i * 1.7f) * 6;
      float cx = px + 70.0f + i * 34.0f;
      float cy = py + 58.0f + bob;
      float sq = 0.35f + 0.65f * fabsf(cosf(t * 0.04f + i * 1.3f));
      FillEllipseC(dc, cx, cy, 11 * sq, 11, RGB(201, 138, 18));
      FillEllipseC(dc, cx, cy, 8.6f * sq, 8.6f, RGB(255, 217, 74));
      FillEllipseC(dc, cx - 2.4f * sq, cy - 2.4f, std::max(1.0f, 2.4f * sq), 3,
                   RGB(255, 242, 176));
    }

    /* питомец в меню, если куплен */
    if (g_petOwned) {
      float bx = px + pw - 90.0f;
      float byy = py + 58.0f + sinf(t * 0.08f) * 6;
      FillEllipseC(dc, bx, byy, 11, 8, RGB(255, 200, 70));
      POINT wing[3] = {{(LONG)bx, (LONG)byy},
                       {(LONG)(bx - 14), (LONG)(byy - 10 - sinf(t * 0.5f) * 6)},
                       {(LONG)(bx - 4), (LONG)(byy + 4)}};
      HGDIOBJ wb = SelectObject(dc, GetBrush(RGB(255, 230, 140)));
      HGDIOBJ wp = SelectObject(dc, GetStockObject(NULL_PEN));
      Polygon(dc, wing, 3);
      SelectObject(dc, wp);
      SelectObject(dc, wb);
      FillEllipseC(dc, bx + 5, byy - 2, 1.6f, 1.6f, RGB(30, 20, 10));
    }

    /* мерцающие искры по краям панели */
    for (int i = 0; i < 8; i++) {
      float a = t * 0.01f + i * 0.8f;
      float sx = (i % 2 == 0 ? px + 30.0f : px + pw - 30.0f) + sinf(a) * 14;
      float sy = py + 50 + fmodf(i * 71.0f, ph - 100.0f) + cosf(a) * 8;
      float tw = 0.5f + 0.5f * sinf(t * 0.08f + i * 1.9f);
      FillEllipseC(dc, sx, sy, 1.2f + tw * 1.6f, 1.2f + tw * 1.6f,
                   Blend(RGB(16, 10, 34), RGB(255, 233, 184), tw));
    }
    DrawTextIn(dc, L"Беги и собирай золото, перепрыгивай камни", px, py + 112, pw, 30, 20, false,
               cream, DT_CENTER | DT_VCENTER);
    DrawTextIn(dc, L"Пробел / \u2191 / тап — прыжок · \u2193 пригнуться · сложность адаптивная", px,
               py + 147, pw, 30, 20, false, cream, DT_CENTER | DT_VCENTER);
    std::wstring diffLine = L"Сложность: " + std::wstring(g_presetNames[g_preset]) + L" (1–4)" +
                            L" · Режим: " + std::wstring(g_modeNames[g_mode]) + L" (M)";
    if (g_daily) {
      int done = 0;
      for (int i = 0; i < 3; i++) {
        if (g_dailyClaimed & (1 << i)) done++;
      }
      diffLine += L" · ежедневный: " + std::to_wstring(g_dailyBest) + L" · миссии " +
                  std::to_wstring(done) + L"/3 · серия " + std::to_wstring(g_streak);
    } else {
      diffLine += L" · D — ежедневный";
    }
    diffLine += L" · A достижения";
    DrawTextIn(dc, diffLine, px, py + 176, pw, 22, 15, false, RGB(205, 185, 135),
               DT_CENTER | DT_VCENTER);
    float pulse = 0.6f + 0.4f * sinf(t * 0.08f);
    DrawTextIn(dc, L"Нажми Пробел или коснись экрана", px, py + 200, pw, 40, 24, true,
               Blend(RGB(120, 100, 40), gold, pulse), DT_CENTER | DT_VCENTER);
    int newN = ShopNewCount();
    std::wstring shopLabel = std::wstring(L"Магазин (B)") +
                             (newN > 0 ? L" \u2726" + std::to_wstring(newN) : L"");
    g_shopBtn = button(px + pw / 2 - 265, py + 262, 170, 36, shopLabel);
    DrawShopGlow(dc, g_shopBtn, newN);
    g_settingsBtn = button(px + pw / 2 - 85, py + 262, 170, 36, L"Настройки (S)");
    g_recordsBtn = button(px + pw / 2 + 95, py + 262, 170, 36, L"Рекорды (R)");
    DrawTextIn(dc, L"В копилке: " + std::to_wstring(g_wallet) + L" золота", px, py + 312, pw, 24,
               15, false, RGB(180, 168, 200), DT_CENTER | DT_VCENTER);
    DrawTextIn(dc,
               L"Забегов: " + std::to_wstring(g_statRuns) + L" · всего золота: " +
                   std::to_wstring(g_statCoins) + L" · лучшее комбо: " +
                   std::to_wstring(g_statBestCombo) + L" · достижения: " +
                   std::to_wstring(AchievementCount()) + L"/" + std::to_wstring(ACH_COUNT) +
                   L" · нед. " + std::to_wstring(g_weekBest) + L" \u00b7 рекорд " + std::to_wstring(g_bestGpm) + L" зл/мин",
               px, py + 340, pw, 20, 13, false, RGB(150, 138, 170), DT_CENTER | DT_VCENTER);
  } else if (state == 2) {
    DrawTextIn(dc, L"Погоня окончена!", px, py + 30, pw, 60, 42, true, gold,
               DT_CENTER | DT_VCENTER);
    DrawTextIn(dc, L"Собрано: " + std::to_wstring(score) + L" золота · " +
                       std::to_wstring(g_meters) + L" м · комбо " +
                       std::to_wstring(g_bestComboRun),
               px, py + 90, pw, 34, 24, false, cream, DT_CENTER | DT_VCENTER);
    std::wstring recLine =
        (g_newBest ? L"\u2605 Новый рекорд: " : L"Рекорд: ") + std::to_wstring(best) +
        L" золота · " + std::to_wstring(bestMeters) + L" м \u00b7 " + std::to_wstring(g_bestGpm) + L" зл/мин";
    DrawTextIn(dc, recLine, px, py + 122, pw, 26, 19, g_newBest, g_newBest ? gold : cream,
               DT_CENTER | DT_VCENTER);

    /* мини-график золота за забег */
    {
      int cw = std::min(360, pw - 120);
      int chh = 44;
      int cx0 = px + (pw - cw) / 2;
      int cy0 = py + 148;
      FillRoundRect(dc, (float)cx0, (float)cy0, (float)cw, (float)chh, 8, RGB(20, 12, 34));
      HGDIOBJ oPen = SelectObject(dc, GetPen(RGB(90, 72, 120), 1, false));
      HGDIOBJ oBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
      RoundRect(dc, cx0, cy0, cx0 + cw, cy0 + chh, 16, 16);
      SelectObject(dc, oBr);
      SelectObject(dc, oPen);
      if (g_runSamples.size() >= 2) {
        int secs = std::max(1, (int)g_runSamples.size() - 1);
        int recordPace = (int)((long long)g_bestGpm * secs / 60);
        int maxV = std::max(1, std::max(g_runSamples.back(), recordPace));
        HGDIOBJ gPen = SelectObject(dc, GetPen(gold, 2, false));
        int prevX = 0, prevY = 0;
        for (size_t i = 0; i < g_runSamples.size(); i++) {
          int xx = cx0 + 4 + (cw - 8) * (int)i / (int)(g_runSamples.size() - 1);
          float frac = std::clamp(g_runSamples[i] / (float)maxV, 0.0f, 1.0f);
          int yy = cy0 + chh - 4 - (int)((chh - 8) * frac);
          if (i > 0) LineC(dc, (float)prevX, (float)prevY, (float)xx, (float)yy, gold, 2);
          prevX = xx;
          prevY = yy;
        }
        SelectObject(dc, gPen);
        if (g_bestGpm > 0) {
          /* пунктир рекордного темпа */
          float fracR = std::clamp(recordPace / (float)maxV, 0.0f, 1.0f);
          int yR = cy0 + chh - 4 - (int)((chh - 8) * fracR);
          for (int xd = cx0 + 2; xd < cx0 + cw - 2; xd += 8) {
            int xe = std::min(xd + 4, cx0 + cw - 2);
            LineC(dc, (float)xd, (float)yR, (float)xe, (float)yR, RGB(190, 150, 70), 1);
          }
        }
      } else {
        DrawTextIn(dc, L"график появится после забега", cx0, cy0, cw, chh, 12, false,
                   RGB(140, 128, 160), DT_CENTER | DT_VCENTER);
      }
    }

    DrawTextIn(dc, L"В копилке: " + std::to_wstring(g_wallet) + L" золота · неделя: " +
                       std::to_wstring(g_weekBest) + (g_weekNew ? L" (+50)" : L""),
               px, py + 198, pw, 24, 16, false, RGB(180, 168, 200), DT_CENTER | DT_VCENTER);
    DrawTextIn(dc, L"Пробел или коснись экрана — ещё раз", px, py + 226, pw, 30, 22, true, gold,
               DT_CENTER | DT_VCENTER);
    int newN = ShopNewCount();
    std::wstring shopLabel = std::wstring(L"Магазин (B)") +
                             (newN > 0 ? L" \u2726" + std::to_wstring(newN) : L"");
    g_shopBtn = button(px + pw / 2 - 265, py + 262, 170, 36, shopLabel);
    DrawShopGlow(dc, g_shopBtn, newN);
    g_settingsBtn = button(px + pw / 2 - 85, py + 262, 170, 36, L"Настройки (S)");
    g_recordsBtn = button(px + pw / 2 + 95, py + 262, 170, 36, L"Рекорды (R)");
  } else if (state == 3) {
    DrawTextIn(dc, L"Настройки", px, py + 26, pw, 50, 40, true, gold, DT_CENTER | DT_VCENTER);

    std::wstring vol =
        L"Громкость звуков: " + std::to_wstring((int)lroundf(g_volume * 100)) + L"%";
    if (g_volume <= 0.001f) vol += L" (выключен)";
    DrawTextIn(dc, vol, px, py + 92, pw, 30, 22, false, cream, DT_CENTER | DT_VCENTER);

    int tx = px + 80;
    int tw = pw - 160;
    int ty = py + 150;
    g_sliderRect = {tx - 12, ty - 20, tx + tw + 12, ty + 28};

    FillRoundRect(dc, (float)tx, (float)(ty - 6), (float)tw, 12, 6, RGB(70, 55, 90));
    if (g_volume > 0.001f) {
      FillRoundRect(dc, (float)tx, (float)(ty - 6), (float)(tw * g_volume), 12, 6, gold);
    }
    for (int i = 0; i <= 10; i++) {
      float x = tx + tw * i / 10.0f;
      LineC(dc, x, ty + 9, x, ty + 13, RGB(120, 100, 140), 1);
    }
    FillEllipseC(dc, tx + tw * g_volume, (float)ty, 11, 11, RGB(255, 233, 176));

    DrawTextIn(dc, L"0%", tx - 42, ty + 12, 36, 20, 14, false, RGB(170, 155, 185),
               DT_RIGHT | DT_VCENTER);
    DrawTextIn(dc, L"100%", tx + tw + 6, ty + 12, 44, 20, 14, false, RGB(170, 155, 185),
               DT_LEFT | DT_VCENTER);

    DrawTextIn(dc, L"\u2190 \u2192 изменить · клик по шкале · M выключить", px, py + 205, pw, 24,
               15, false, RGB(180, 168, 200), DT_CENTER | DT_VCENTER);

    g_backBtn = button(px + pw / 2 - 90, py + 275, 180, 36, L"Назад (Enter)");
  } else if (state == 6) {
    DrawTextIn(dc, L"Достижения", px, py + 16, pw, 50, 36, true, gold, DT_CENTER | DT_VCENTER);
    int order[ACH_COUNT];
    for (int i = 0; i < ACH_COUNT; i++) order[i] = i;
    std::sort(order, order + ACH_COUNT, [](int a, int b) {
      bool ga = (g_achMask & (1 << a)) != 0;
      bool gb = (g_achMask & (1 << b)) != 0;
      if (ga != gb) return ga;
      return a < b;
    });
    int listTop = py + 76;
    int listBottom = py + ph - 70;
    int maxScroll = std::max(0, ACH_COUNT * 36 - (listBottom - listTop));
    g_achScroll = std::clamp(g_achScroll, 0, maxScroll);
    for (int row = 0; row < ACH_COUNT; row++) {
      int i = order[row];
      bool got = (g_achMask & (1 << i)) != 0;
      int ry = listTop + row * 36 - g_achScroll;
      if (ry < listTop - 8 || ry > listBottom) continue;
      DrawTextIn(dc, std::wstring(got ? L"\u2713 " : L"\u00b7 ") + g_achievements[i].name,
                 px + 60, ry, 260, 24, 16, true,
                 got ? RGB(120, 220, 140) : RGB(120, 110, 135), DT_LEFT | DT_VCENTER);
      DrawTextIn(dc, g_achievements[i].desc, px + 330, ry, pw - 390, 24, 13, false,
                 got ? RGB(220, 210, 235) : RGB(110, 100, 125), DT_LEFT | DT_VCENTER);
      if (!got) {
        int cur = 0, goal = 1;
        AchProgress(i, cur, goal);
        float frac = goal > 0 ? std::clamp(cur / (float)goal, 0.0f, 1.0f) : 0.0f;
        FillRoundRect(dc, (float)(px + 330), (float)(ry + 20), 200, 4, 2, RGB(60, 50, 80));
        FillRoundRect(dc, (float)(px + 330), (float)(ry + 20), 200 * frac, 4, 2,
                      RGB(150, 130, 190));
        DrawTextIn(dc, std::to_wstring(cur) + L"/" + std::to_wstring(goal), px + 540, ry, 90,
                   24, 12, false, RGB(130, 120, 155), DT_LEFT | DT_VCENTER);
      }
    }
    if (maxScroll > 0) {
      int visible = listBottom - listTop;
      int barH = std::max(20, visible * visible / (ACH_COUNT * 36));
      int barY = listTop + (visible - barH) * g_achScroll / maxScroll;
      FillRoundRect(dc, (float)(px + pw - 16), (float)barY, 6, (float)barH, 3,
                    RGB(90, 80, 120));
    }
    g_backBtn = button(px + pw / 2 - 90, py + ph - 60, 180, 36, L"Назад (A)");
  } else if (state == 5) {
    DrawTextIn(dc, L"Пауза", px, py + 20, pw, 60, 42, true, gold, DT_CENTER | DT_VCENTER);
    DrawTextIn(dc, L"Esc / Пробел / клик по экрану: продолжить", px, py + 84, pw, 26, 20, false, cream,
               DT_CENTER | DT_VCENTER);
    DrawTextIn(dc, L"Метров: " + std::to_wstring(g_meters) + L"  \u00b7  Золото: " +
                       std::to_wstring(score) + L"  \u00b7  Комбо: " + std::to_wstring(g_combo) +
                       L"  \u00b7  Золото/мин: " + std::to_wstring(GoldPerMinute()),
               px, py + 116, pw, 24, 17, true, RGB(255, 220, 130), DT_CENTER | DT_VCENTER);
    g_pauseContinue = button(px + pw / 2 - 361, py + 160, 170, 40, L"Продолжить");
    g_pauseMenu = button(px + pw / 2 - 177, py + 160, 170, 40, L"В меню");
    g_pauseRestart = button(px + pw / 2 + 7, py + 160, 170, 40, L"Заново (R)");
    g_pauseSettings = button(px + pw / 2 + 191, py + 160, 170, 40, L"Настройки (S)");
    DrawTextIn(dc, L"Q: выйти из игры", px, py + 232, pw, 24, 16, false,
               RGB(180, 168, 200), DT_CENTER | DT_VCENTER);
  } else if (state == 7) {
    DrawTextIn(dc, L"Рекорды", px, py + 16, pw, 50, 40, true, gold, DT_CENTER | DT_VCENTER);
    const wchar_t* names[6] = {L"Лучший забег", L"Метры",       L"Комбо",
                              L"Золото/мин",   L"Всего золота", L"Неделя"};
    std::wstring values[6] = {std::to_wstring(best) + L" золота",
                              std::to_wstring(bestMeters) + L" м",
                              std::to_wstring(g_statBestCombo),
                              std::to_wstring(g_bestGpm),
                              std::to_wstring(g_statCoins),
                              std::to_wstring(g_weekBest)};
    int vals[6] = {best, bestMeters, g_statBestCombo, g_bestGpm, g_statCoins, g_weekBest};
    int tiers[6][3] = {{100, 300, 600},    {500, 1000, 1500},  {8, 16, 32},
                       {300, 600, 1000},  {1000, 5000, 20000}, {100, 300, 600}};
    int nearGap = -1;
    int nearRow = -1;
    for (int i = 0; i < 6; i++) {
      int ry = py + 72 + i * 32;
      int tier = MedalTier(vals[i], tiers[i][0], tiers[i][1], tiers[i][2]);
      float pop = std::min(1.0f, g_recordsAnim / 20.0f);
      float mr = 6 * pop;
      if (mr > 0.2f) {
        FillEllipseC(dc, (float)(px + 64), (float)(ry + 13), mr, mr, g_medalColors[tier]);
        if (tier == 3) {
          float glow = 0.35f + 0.3f * sinf(t * 0.15f);
          HGDIOBJ gp = SelectObject(dc, GetPen(Blend(RGB(120, 90, 20), RGB(255, 217, 74), glow), 2, false));
          HGDIOBJ gb = SelectObject(dc, GetStockObject(NULL_BRUSH));
          Ellipse(dc, (int)(px + 64 - mr - 4), (int)(ry + 13 - mr - 4), (int)(px + 64 + mr + 4),
                  (int)(ry + 13 + mr + 4));
          SelectObject(dc, gb);
          SelectObject(dc, gp);
        }
      }
      DrawTextIn(dc, names[i], px + 80, ry, 300, 26, 19, false, RGB(216, 200, 176),
                 DT_LEFT | DT_VCENTER);
      DrawTextIn(dc, values[i], px + pw - 380, ry, 300, 26, 19, true, gold,
                 DT_RIGHT | DT_VCENTER);
      /* прогресс до следующей медали */
      int frac = 100;
      if (tier < 3) {
        int lo = tier == 0 ? 0 : tiers[i][tier - 1];
        int hi = tiers[i][tier];
        frac = hi > lo ? std::clamp((vals[i] - lo) * 100 / (hi - lo), 0, 100) : 0;
      }
      FillRoundRect(dc, (float)(px + pw - 220), (float)(ry + 20), 140, 3, 1, RGB(70, 56, 96));
      if (frac > 0) {
        FillRoundRect(dc, (float)(px + pw - 220), (float)(ry + 20), 140 * frac / 100.0f, 3, 1,
                      g_medalColors[std::min(3, tier + 1)]);
      }
      if (tier < 3) {
        int gap = tiers[i][tier] - vals[i];
        if (nearGap < 0 || gap < nearGap) {
          nearGap = gap;
          nearRow = i;
        }
      }
    }
    if (nearRow >= 0) {
      DrawTextIn(dc, std::wstring(L"Ближайшая медаль: ") + names[nearRow] + L" \u00b7 ещё " +
                         std::to_wstring(nearGap),
                 px, py + ph - 98, pw, 22, 15, false, RGB(200, 185, 150), DT_CENTER | DT_VCENTER);
    }
    g_backBtn = button(px + pw / 2 + 10, py + ph - 60, 170, 36, L"Назад (Esc)");
    g_resetBtn = button(px + pw / 2 - 180, py + ph - 60, 170, 36, L"Сбросить (X)");

    if (g_confirmReset) {
      int dw = 360;
      int dh = 130;
      int dx = px + (pw - dw) / 2;
      int dy = py + (ph - dh) / 2;
      FillRoundRect(dc, (float)dx, (float)dy, (float)dw, (float)dh, 14, RGB(16, 10, 34));
      HGDIOBJ oPen = SelectObject(dc, GetPen(RGB(255, 138, 128), 2, false));
      HGDIOBJ oBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
      RoundRect(dc, dx, dy, dx + dw, dy + dh, 28, 28);
      SelectObject(dc, oBr);
      SelectObject(dc, oPen);
      DrawTextIn(dc, L"Сбросить все рекорды?", dx, dy + 16, dw, 30, 18, true,
                 RGB(255, 138, 128), DT_CENTER | DT_VCENTER);
      DrawTextIn(dc, L"Это нельзя отменить", dx, dy + 46, dw, 22, 14, false,
                 RGB(200, 185, 150), DT_CENTER | DT_VCENTER);
      g_resetYes = button(dx + dw / 2 - 125, dy + 80, 110, 30, L"Да");
      g_resetNo = button(dx + dw / 2 + 15, dy + 80, 110, 30, L"Нет");
    }
  } else {
    /* магазин / скины */
    /* вкладки магазина с числом новинок */
    {
      const wchar_t* names[3] = {L"Предметы", L"Скины", L"Питомцы"};
      int tabW = (pw - 80) / 3;
      for (int i = 0; i < 3; i++) {
        int tx2 = px + 40 + i * tabW;
        int ty2 = py + 12;
        int cnt = ShopNewCountPage(i);
        std::wstring label = std::wstring(names[i]) + (cnt > 0 ? L" \u2726" + std::to_wstring(cnt) : L"");
        bool cur = i == g_shopPage;
        FillRoundRect(dc, (float)(tx2 + 4), (float)ty2, (float)(tabW - 8), 34, 9,
                      cur ? RGB(52, 38, 76) : RGB(24, 16, 42));
        DrawTextIn(dc, label, tx2 + 4, ty2, tabW - 8, 34, 16, cur,
                   cur ? gold : RGB(150, 135, 175), DT_CENTER | DT_VCENTER);
        g_shopTabRects[i] = {tx2 + 4, ty2, tx2 + tabW - 4, ty2 + 34};
      }
    }
    std::wstring header = L"Золото в копилке: " + std::to_wstring(g_wallet);
    int affordSum = AffordableTotal();
    if (affordSum > 0) header += L" \u00b7 доступно на " + std::to_wstring(affordSum);
    if (!g_purchaseLog.empty()) header += L" \u00b7 куплено: " + g_purchaseLog.back();
    DrawTextIn(dc, header, px, py + 62, pw, 24, 16,
               false, RGB(200, 185, 150), DT_CENTER | DT_VCENTER);

    int rx = px + 24;
    int rw = pw - 48;
    if (g_shopPage == 0) {
      for (int i = 0; i < 7; i++) {
      int ry = py + 92 + i * 52;
      int rh = 48;
      g_shopRows[i] = {rx, ry, rx + rw, ry + rh};

      bool sel = i == g_shopSel;
      bool hov = InRect(g_shopRows[i], g_mouseX, g_mouseY);
      bool maxedRow = (i == 5 && g_permHeart >= 3) || (i == 6 && g_permMagnet >= 1);
      bool afford = !maxedRow && g_wallet >= g_items[i].price;
      bool isNew = afford && (i == 5 ? g_permHeart == 0 : (i == 6 ? g_permMagnet == 0 : g_stock[i] == 0));
      FillRoundRect(dc, (float)rx, (float)ry, (float)rw, (float)rh, 12,
                    sel ? RGB(52, 38, 76) : (hov ? RGB(42, 30, 66) : RGB(28, 20, 46)));

      HGDIOBJ old = SelectObject(dc, GetPen(sel ? RGB(255, 200, 60)
                                                : (hov ? RGB(130, 105, 170)
                                                       : (afford ? RGB(110, 170, 100) : RGB(70, 56, 96))),
                                          2, false));
      HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
      RoundRect(dc, rx, ry, rx + rw, ry + rh, 24, 24);
      SelectObject(dc, oldBr);
      SelectObject(dc, old);

      DrawItemIcon(dc, i, (float)(rx + 32), (float)(ry + 24));

      DrawTextIn(dc, std::wstring(g_items[i].name) + (isNew ? L" \u2726" : L""), rx + 64, ry + 1, rw - 240, 24, 18, true, cream,
                 DT_LEFT | DT_VCENTER);
      DrawTextIn(dc, g_items[i].sub, rx + 64, ry + 22, rw - 240, 18, 13, false,
                 RGB(170, 155, 185), DT_LEFT | DT_VCENTER);

      int have = i == 5 ? g_permHeart : (i == 6 ? g_permMagnet : g_stock[i]);
      if (have > 0) {
        DrawTextIn(dc, L"\u00d7" + std::to_wstring(have), rx + rw - 262, ry, 70, rh, 17, true,
                   RGB(120, 220, 140), DT_RIGHT | DT_VCENTER);
      }
      bool maxed = (i == 5 && g_permHeart >= 3) || (i == 6 && g_permMagnet >= 1);
      std::wstring priceText =
          maxed ? std::wstring(L"макс") : (std::to_wstring(g_items[i].price) + L" золота");
      DrawTextIn(dc, priceText, rx + rw - 176, ry, 160, rh, 17, true,
                 maxed ? RGB(120, 220, 140)
                       : (g_wallet >= g_items[i].price ? gold : RGB(140, 120, 110)),
                 DT_RIGHT | DT_VCENTER);
      if (afford) FillEllipseC(dc, (float)(rx + 11), (float)(ry + rh / 2), 4, 4, RGB(120, 220, 140));
      }
    } else if (g_shopPage == 1) {
      for (int i = 0; i < SKIN_COUNT; i++) {
        int ry = py + 96 + i * 64;
        int rh = 56;
        g_shopRows[i] = {rx, ry, rx + rw, ry + rh};

        bool sel = i == g_shopSel;
        bool hov = InRect(g_shopRows[i], g_mouseX, g_mouseY);
        bool full = g_achMask == (1 << ACH_COUNT) - 1;
        bool owned = (g_skinOwned & (1 << i)) != 0 || (i == SKIN_COUNT - 1 && full);
        bool afford = !owned && !(i == SKIN_COUNT - 1 && !full) && g_wallet >= g_skins[i].price;
        FillRoundRect(dc, (float)rx, (float)ry, (float)rw, (float)rh, 12,
                      sel ? RGB(52, 38, 76) : (hov ? RGB(42, 30, 66) : RGB(28, 20, 46)));

        HGDIOBJ old = SelectObject(dc, GetPen(sel ? RGB(255, 200, 60)
                                                  : (hov ? RGB(130, 105, 170)
                                                         : (afford ? RGB(110, 170, 100) : RGB(70, 56, 96))),
                                            2, false));
        HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
        RoundRect(dc, rx, ry, rx + rw, ry + rh, 24, 24);
        SelectObject(dc, oldBr);
        SelectObject(dc, old);

        /* цветной значок скина */
        FillEllipseC(dc, (float)(rx + 32), (float)(ry + rh / 2), 14, 14, g_skins[i].robe);
        FillEllipseC(dc, (float)(rx + 32), (float)(ry + rh / 2), 8, 8, g_skins[i].accent);

        DrawTextIn(dc, std::wstring(g_skins[i].name) + (afford ? L" \u2726" : L""), rx + 64, ry + 2, rw - 240, 26, 18, true, cream,
                   DT_LEFT | DT_VCENTER);
        const wchar_t* sub = i == g_skinSel
                                 ? L"выбран"
                                 : (i == SKIN_COUNT - 1 && !full
                                        ? L"секрет"
                                        : (owned ? L"куплен" : L"не куплен"));
        DrawTextIn(dc, sub, rx + 64, ry + 28, rw - 240, 20, 13, false, RGB(170, 155, 185),
                   DT_LEFT | DT_VCENTER);

        std::wstring right =
            i == SKIN_COUNT - 1 && !full
                ? std::wstring(L"???")
                : (owned ? std::wstring(i == g_skinSel ? L"надет" : L"есть")
                         : (std::to_wstring(g_skins[i].price) + L" золота"));
        DrawTextIn(dc, right, rx + rw - 176, ry, 160, rh, 17, true,
                   i == SKIN_COUNT - 1 && !full
                       ? RGB(140, 120, 110)
                       : (owned ? RGB(120, 220, 140)
                                : (g_wallet >= g_skins[i].price ? gold : RGB(140, 120, 110))),
                   DT_RIGHT | DT_VCENTER);
        if (afford) FillEllipseC(dc, (float)(rx + 11), (float)(ry + rh / 2), 4, 4, RGB(120, 220, 140));
      }
    } else {
      /* питомец */
      int ry = py + 96;
      int rh = 56;
      g_shopRows[0] = {rx, ry, rx + rw, ry + rh};

      bool sel0 = g_shopSel == 0;
      bool hov0 = InRect(g_shopRows[0], g_mouseX, g_mouseY);
      FillRoundRect(dc, (float)rx, (float)ry, (float)rw, (float)rh, 12,
                    sel0 ? RGB(52, 38, 76) : (hov0 ? RGB(42, 30, 66) : RGB(28, 20, 46)));
      HGDIOBJ old = SelectObject(dc, GetPen(sel0 ? RGB(255, 200, 60) : (hov0 ? RGB(130, 105, 170) : RGB(70, 56, 96)), 2, false));
      HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
      RoundRect(dc, rx, ry, rx + rw, ry + rh, 24, 24);
      SelectObject(dc, oldBr);
      SelectObject(dc, old);

      FillEllipseC(dc, (float)(rx + 32), (float)(ry + rh / 2), 12, 9, RGB(255, 200, 70));
      POINT wing[3] = {{(LONG)(rx + 32), (LONG)(ry + rh / 2)},
                       {(LONG)(rx + 20), (LONG)(ry + rh / 2 - 12)},
                       {(LONG)(rx + 26), (LONG)(ry + rh / 2 + 4)}};
      oldBr = SelectObject(dc, GetBrush(RGB(255, 230, 140)));
      HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
      Polygon(dc, wing, 3);
      SelectObject(dc, oldPen);
      SelectObject(dc, oldBr);

      DrawTextIn(dc, std::wstring(L"Птица-компаньон") + (!g_petOwned && g_wallet >= 300 ? L" \u2726" : L""), rx + 64, ry + 2, rw - 240, 26, 18, true, cream,
                 DT_LEFT | DT_VCENTER);
      DrawTextIn(dc, L"Летит рядом и подбирает монеты", rx + 64, ry + 28, rw - 240, 20, 13,
                 false, RGB(170, 155, 185), DT_LEFT | DT_VCENTER);
      DrawTextIn(dc, g_petOwned ? L"куплен" : L"300 золота", rx + rw - 176, ry, 160, rh, 17,
                 true,
                 g_petOwned ? RGB(120, 220, 140)
                            : (g_wallet >= 300 ? gold : RGB(140, 120, 110)),
                 DT_RIGHT | DT_VCENTER);
      if (!g_petOwned && g_wallet >= 300)
        FillEllipseC(dc, (float)(rx + 11), (float)(ry + rh / 2), 4, 4, RGB(120, 220, 140));

      /* уровень магнита питомца */
      int ry2 = ry + 60;
      g_shopRows[1] = {rx, ry2, rx + rw, ry2 + rh};
      bool sel1 = g_shopSel == 1;
      bool hov1 = InRect(g_shopRows[1], g_mouseX, g_mouseY);
      FillRoundRect(dc, (float)rx, (float)ry2, (float)rw, (float)rh, 12,
                    sel1 ? RGB(52, 38, 76) : (hov1 ? RGB(42, 30, 66) : RGB(28, 20, 46)));
      HGDIOBJ old2 = SelectObject(dc, GetPen(sel1 ? RGB(255, 200, 60) : (hov1 ? RGB(130, 105, 170) : RGB(70, 56, 96)), 2, false));
      HGDIOBJ oldBr2 = SelectObject(dc, GetStockObject(NULL_BRUSH));
      RoundRect(dc, rx, ry2, rx + rw, ry2 + rh, 24, 24);
      SelectObject(dc, oldBr2);
      SelectObject(dc, old2);

      FillEllipseC(dc, (float)(rx + 32), (float)(ry2 + rh / 2), 13, 10, RGB(210, 60, 60));
      FillEllipseC(dc, (float)(rx + 32), (float)(ry2 + rh / 2), 6, 4, RGB(40, 16, 16));

      DrawTextIn(dc, std::wstring(L"Радиус питомца +1") + (g_petOwned && g_petMagnetLvl == 0 && g_wallet >= 200 ? L" \u2726" : L""), rx + 64, ry2 + 2, rw - 240, 26, 18, true, cream,
                 DT_LEFT | DT_VCENTER);
      DrawTextIn(dc, L"Уровень " + std::to_wstring(g_petMagnetLvl) + L"/3", rx + 64, ry2 + 28,
                 rw - 240, 20, 13, false, RGB(170, 155, 185), DT_LEFT | DT_VCENTER);

      bool maxed2 = g_petMagnetLvl >= 3;
      std::wstring status2 =
          maxed2 ? std::wstring(L"макс")
                 : (g_petOwned ? std::wstring(L"200 золота") : std::wstring(L"нужен питомец"));
      DrawTextIn(dc, status2, rx + rw - 176, ry2, 160, rh, 17, true,
                 maxed2 ? RGB(120, 220, 140)
                        : (g_petOwned && g_wallet >= 200 ? gold : RGB(140, 120, 110)),
                 DT_RIGHT | DT_VCENTER);
      if (g_petOwned && g_petMagnetLvl < 3 && g_wallet >= 200)
        FillEllipseC(dc, (float)(rx + 11), (float)(ry2 + rh / 2), 4, 4, RGB(120, 220, 140));

      /* скин питомца */
      int ry3 = ry2 + 60;
      g_shopRows[2] = {rx, ry3, rx + rw, ry3 + rh};
      bool sel2 = g_shopSel == 2;
      bool hov2 = InRect(g_shopRows[2], g_mouseX, g_mouseY);
      FillRoundRect(dc, (float)rx, (float)ry3, (float)rw, (float)rh, 12,
                    sel2 ? RGB(52, 38, 76) : (hov2 ? RGB(42, 30, 66) : RGB(28, 20, 46)));
      HGDIOBJ old3 = SelectObject(dc, GetPen(sel2 ? RGB(255, 200, 60) : (hov2 ? RGB(130, 105, 170) : RGB(70, 56, 96)), 2, false));
      HGDIOBJ oldBr3 = SelectObject(dc, GetStockObject(NULL_BRUSH));
      RoundRect(dc, rx, ry3, rx + rw, ry3 + rh, 24, 24);
      SelectObject(dc, oldBr3);
      SelectObject(dc, old3);

      const COLORREF swatch[3] = {RGB(255, 200, 70), RGB(150, 210, 255), RGB(230, 140, 220)};
      FillEllipseC(dc, (float)(rx + 32), (float)(ry3 + rh / 2), 12, 9, swatch[g_petSkin]);
      FillEllipseC(dc, (float)(rx + 26), (float)(ry3 + rh / 2 - 6), 6, 4, RGB(255, 245, 210));

      DrawTextIn(dc, std::wstring(L"Скин питомца") + (g_petOwned && g_petSkin == 0 && g_wallet >= 100 ? L" \u2726" : L""), rx + 64, ry3 + 2, rw - 240, 26, 18, true, cream,
                 DT_LEFT | DT_VCENTER);
      DrawTextIn(dc, L"Цвет " + std::to_wstring(g_petSkin + 1) + L"/3", rx + 64, ry3 + 28,
                 rw - 240, 20, 13, false, RGB(170, 155, 185), DT_LEFT | DT_VCENTER);

      bool maxed3 = g_petSkin >= 2;
      std::wstring status3 = maxed3 ? std::wstring(L"макс")
                                    : (g_petOwned ? std::wstring(L"100 золота")
                                                  : std::wstring(L"нужен питомец"));
      DrawTextIn(dc, status3, rx + rw - 176, ry3, 160, rh, 17, true,
                 maxed3 ? RGB(120, 220, 140)
                        : (g_petOwned && g_wallet >= 100 ? gold : RGB(140, 120, 110)),
                 DT_RIGHT | DT_VCENTER);
      if (g_petOwned && g_petSkin < 2 && g_wallet >= 100)
        FillEllipseC(dc, (float)(rx + 11), (float)(ry3 + rh / 2), 4, 4, RGB(120, 220, 140));
    }

    DrawTextIn(dc, L"\u2191 \u2193 выбрать · Enter купить/надеть · Tab страница · клик · \u2726 новое", px,
               py + ph - 92, pw, 22, 14, false, RGB(180, 168, 200),
               DT_CENTER | DT_VCENTER);
    g_backBtn = button(px + pw / 2 - 270, py + ph - 60, 170, 36, L"Назад (Esc)");
    g_buyAllBtn = button(px + pw / 2 + 100, py + ph - 60, 170, 36, L"Купить всё (K)");

    /* золотые искры от покупки */
    for (const Particle& p : g_shopParts) {
      FillEllipseC(dc, p.x, p.y, p.r, p.r, Blend(RGB(16, 10, 34), p.c, std::clamp(p.life, 0.0f, 1.0f)));
    }

    /* всплывающая цена «−N» */
    for (const FloatLabel& fl : g_floatLabels) {
      DrawTextIn(dc, fl.text, (int)fl.x - 50, (int)fl.y - 12, 100, 22, 16, true,
                 Blend(RGB(16, 10, 34), RGB(255, 217, 74), std::clamp(fl.life, 0.0f, 1.0f)),
                 DT_CENTER | DT_VCENTER);
    }

    /* подтверждение дорогой покупки */
    if (g_confirmBuy != -1) {
      std::wstring name = g_confirmBuy == -2 ? L"всё доступное" : ShopRowName(g_confirmBuy);
      int price = g_confirmBuy == -2 ? AffordableAllTotal() : PriceToSpend(g_confirmBuy);
      int dw = 380;
      int dh = 140;
      int dx = px + (pw - dw) / 2;
      int dy = py + (ph - dh) / 2;
      FillRoundRect(dc, (float)dx, (float)dy, (float)dw, (float)dh, 14, RGB(16, 10, 34));
      HGDIOBJ oPen = SelectObject(dc, GetPen(RGB(255, 200, 60), 2, false));
      HGDIOBJ oBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
      RoundRect(dc, dx, dy, dx + dw, dy + dh, 28, 28);
      SelectObject(dc, oBr);
      SelectObject(dc, oPen);
      DrawTextIn(dc, L"Купить «" + name + L"»?", dx, dy + 14, dw, 30, 18, true, gold,
                 DT_CENTER | DT_VCENTER);
      DrawTextIn(dc, L"Цена: " + std::to_wstring(price) + L" золота", dx, dy + 46, dw, 26, 18,
                 false, cream, DT_CENTER | DT_VCENTER);
      g_confirmYes = button(dx + dw / 2 - 130, dy + 86, 120, 32, L"Да");
      g_confirmNo = button(dx + dw / 2 + 10, dy + 86, 120, 32, L"Нет");
    }
  }
}

void DrawShield(HDC dc) {
  if (!g_shield || state != 1) return;
  float gy = GroundY();
  float by = gy - boy.jumpY;
  float cy = by - 34;
  float r = 40 + 2 * sinf(t * 0.2f);

  HGDIOBJ old = SelectObject(dc, GetPen(RGB(150, 220, 255), 2, false));
  HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
  Ellipse(dc, (int)(boy.x + 2 - r * 0.8f), (int)(cy - r), (int)(boy.x + 2 + r * 0.8f),
          (int)(cy + r));
  SelectObject(dc, oldBr);
  SelectObject(dc, old);

  FillEllipseC(dc, boy.x - 12, cy - 22, 4, 6, RGB(200, 240, 255));
}

void DrawPet(HDC dc) {
  if (state != 1 || !g_petOwned) return;
  static const COLORREF bodyCols[3] = {RGB(255, 200, 70), RGB(150, 210, 255),
                                       RGB(230, 140, 220)};
  static const COLORREF wingCols[3] = {RGB(255, 230, 140), RGB(200, 235, 255),
                                       RGB(245, 200, 240)};
  float flap = sinf(t * 0.5f) * 6;
  float px = g_petX;
  float py = g_petY + sinf(t * 0.08f) * 3;

  /* награда за все достижения: радужные искры */
  if (g_achMask == (1 << ACH_COUNT) - 1) {
    const COLORREF rc[6] = {RGB(255, 90, 90),  RGB(255, 180, 60), RGB(255, 240, 90),
                            RGB(120, 230, 120), RGB(90, 170, 255), RGB(210, 120, 255)};
    for (int i = 0; i < 6; i++) {
      float a = t * 0.05f + i * PI_F / 3;
      FillEllipseC(dc, px + cosf(a) * 18, py + sinf(a) * 12, 2.2f, 2.2f, rc[i]);
    }
  }

  /* аура по уровню магнита */
  if (g_petMagnetLvl > 0) {
    const COLORREF auraCol[4] = {0, RGB(120, 200, 255), RGB(200, 140, 255),
                                 RGB(255, 230, 140)};
    float ar = 18.0f + g_petMagnetLvl * 5.0f + sinf(t * 0.1f) * 2;
    HGDIOBJ old = SelectObject(dc, GetPen(auraCol[g_petMagnetLvl], 2, false));
    HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, (int)(px - ar), (int)(py - ar), (int)(px + ar), (int)(py + ar));
    SelectObject(dc, oldBr);
    SelectObject(dc, old);
  }

  /* тело */
  bool golden = g_petGoldTime > 0;
  FillEllipseC(dc, px, py, 11, 8, golden ? RGB(255, 235, 110) : bodyCols[g_petSkin]);

  /* машущее крыло */
  POINT wing[3] = {{(LONG)px, (LONG)py},
                   {(LONG)(px - 14), (LONG)(py - 10 - flap)},
                   {(LONG)(px - 4), (LONG)(py + 4)}};
  HGDIOBJ oldBr = SelectObject(dc, GetBrush(golden ? RGB(255, 250, 200) : wingCols[g_petSkin]));
  HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  Polygon(dc, wing, 3);
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);

  /* глаз и клюв */
  FillEllipseC(dc, px + 5, py - 2, 1.6f, 1.6f, RGB(30, 20, 10));
  POINT beak[3] = {{(LONG)(px + 10), (LONG)(py - 1)},
                   {(LONG)(px + 17), (LONG)(py + 1)},
                   {(LONG)(px + 10), (LONG)(py + 4)}};
  oldBr = SelectObject(dc, GetBrush(RGB(230, 120, 40)));
  oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  Polygon(dc, beak, 3);
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);

  if (golden) {
    FillEllipseC(dc, px - 8 + sinf(t * 0.4f) * 6, py - 10, 2, 2, RGB(255, 255, 220));
    FillEllipseC(dc, px + 6, py + 8 + cosf(t * 0.5f) * 5, 1.6f, 1.6f, RGB(255, 255, 220));
  }
}

void DrawToast(HDC dc) {
  if (g_achToastId < 0 || g_achToastTime <= 0) return;
  int bw = std::min(440, W - 40);
  int bx = (W - bw) / 2;
  int by = 84;

  FillRoundRect(dc, (float)bx, (float)by, (float)bw, 46, 10, RGB(20, 12, 38));
  HGDIOBJ oldPen = SelectObject(dc, GetPen(RGB(255, 217, 74), 2, false));
  HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, bx, by, bx + bw, by + 46, 20, 20);
  SelectObject(dc, oldBr);
  SelectObject(dc, oldPen);

  DrawTextIn(dc, L"\u2605 Достижение: " + std::wstring(g_achievements[g_achToastId].name),
             bx + 16, by + 4, bw - 32, 22, 16, true, RGB(255, 217, 74), DT_LEFT | DT_VCENTER);
  DrawTextIn(dc, g_achievements[g_achToastId].desc, bx + 16, by + 24, bw - 32, 18, 13, false,
             RGB(220, 210, 235), DT_LEFT | DT_VCENTER);
}

void Render() {
  if (!g_memDC) return;
  HDC dc = g_memDC;
  float gy = GroundY();
  const Biome& bio = g_biomes[g_biome];

  /* тряска экрана при уроне */
  int shx = 0, shy = 0;
  if (g_shake > 0 && state == 1) {
    shx = (int)(sinf(t * 2.7f) * g_shake);
    shy = (int)(cosf(t * 3.1f) * g_shake * 0.7f);
  }
  SetViewportOrgEx(dc, shx, shy, nullptr);

  /* небо */
  GradientRect(dc, 0, 0, W, (int)(gy * 0.55f), bio.skyTop, bio.skyMid);
  GradientRect(dc, 0, (int)(gy * 0.55f), W, (int)(gy - gy * 0.55f), bio.skyMid, bio.skyBottom);

  DrawStars(dc, gy, bio);
  DrawMoon(dc, gy, bio);
  DrawDunes(dc, gy, bio);
  DrawGround(dc, gy, bio);
  DrawChase(dc);
  DrawBoss(dc);

  /* эффект песчаной бури */
  if (state == 1 && EventActive() && g_events[g_event].fx == 1) {
    for (int i = 0; i < 26; i++) {
      float sx = fmodf(i * 97.3f - t * 16.0f, (float)W);
      if (sx < 0) sx += W;
      float sy = fmodf(i * 61.7f + t * 3.0f, gy);
      LineC(dc, sx, sy, sx + 26, sy - 2, RGB(120, 92, 64), 1);
    }
  }

  for (const Coin& c : coins) DrawCoin(dc, c, gy);
  for (const Pickup& p : pickups) DrawPickup(dc, p, gy);

  /* золотые метеоры с огненным следом */
  for (const Meteor& m : meteors) {
    /* тень на земле и предупреждение при падении */
    FillEllipseC(dc, m.x, gy - 3, 12 + std::min(22.0f, std::max(0.0f, m.y) * 0.03f), 4,
                 RGB(40, 22, 24));
    if (m.y > gy - 220 && m.y > 0) {
      COLORREF wc = Blend(RGB(120, 30, 30), RGB(255, 90, 80), 0.5f + 0.5f * sinf(t * 0.4f));
      DrawTextIn(dc, L"!", (int)m.x - 10, (int)std::max(40.0f, m.y - 32), 20, 24, 18, true, wc,
                 DT_CENTER | DT_VCENTER);
    }
    LineC(dc, m.x + 18, m.y - 18, m.x, m.y, RGB(255, 180, 60), 4);
    FillEllipseC(dc, m.x, m.y, 11, 11, RGB(255, 180, 60));
    FillEllipseC(dc, m.x - 1, m.y - 1, 7, 7, RGB(255, 217, 74));
    FillEllipseC(dc, m.x - 2, m.y - 2, 3.5f, 3.5f, RGB(255, 242, 176));
  }

  for (const Drop& d : drops) {
    bool icy = g_biome == 5;
    FillEllipseC(dc, d.x, d.y, 3, 6, icy ? RGB(220, 245, 255) : RGB(140, 230, 255));
    LineC(dc, d.x, d.y - 8, d.x, d.y - 2, icy ? RGB(255, 255, 255) : RGB(200, 255, 240), 2);
  }
  for (const Rock& r : rocks) {
    if (r.type == 1) {
      DrawBird(dc, r, gy);
    } else if (r.type == 3) {
      DrawPit(dc, r, gy);
    } else if (r.type == 4) {
      DrawCactus(dc, r, gy);
    } else if (r.type == 5) {
      DrawSnake(dc, r, gy);
    } else if (r.type == 6) {
      DrawRoller(dc, r, gy);
    } else if (r.type == 7) {
      DrawStalactite(dc, r, gy);
    } else if (r.type == 8) {
      DrawStalagmite(dc, r, gy);
    } else if (r.type == 9) {
      DrawBat(dc, r, gy);
    } else {
      DrawRock(dc, r, gy);
    }
  }

  /* красный «!» за 3 секунды до появления катящегося валуна */
  if (g_boulderWarn > 0) {
    float frac = std::clamp(g_boulderWarn / 180.0f, 0.0f, 1.0f);
    float wx = (float)(W - 54), wy = gy - 56;
    float pulse = 0.5f + 0.5f * sinf(t * 0.3f);
    HGDIOBJ op = SelectObject(dc, GetPen(RGB(255, 59, 48), 3, true));
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, (int)(wx - 32), (int)(wy - 32), (int)(wx + 32), (int)(wy + 32));
    SelectObject(dc, ob);
    SelectObject(dc, op);
    /* заполняющаяся по кругу шкала оставшегося времени */
    for (int i = 0; i < 16; i++) {
      float a = -1.5708f + (float)i / 16.0f * 6.2832f;
      if ((float)i / 16.0f < 1.0f - frac) {
        FillEllipseC(dc, wx + cosf(a) * 32, wy + sinf(a) * 32, 2.2f, 2.2f, RGB(255, 59, 48));
      }
    }
    COLORREF wc = pulse > 0.5f ? RGB(255, 59, 48) : RGB(255, 130, 120);
    DrawTextIn(dc, L"!", (int)(wx - 30), (int)(wy - 30), 60, 60, 46, true, wc,
               DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }

  DrawBoySide(dc);
  DrawShield(dc);
  DrawPet(dc);

  for (const Particle& p : parts) {
    float rr = p.r * std::max(0.2f, p.life);
    FillEllipseC(dc, p.x, p.y, rr, rr, p.c);
  }

  if (g_hurtFlash > 0) {
    FillRectAlpha(dc, 0, 0, W, H, g_flashColor, g_hurtFlash / 18.0f * 0.35f);
  }

  DrawWeather(dc, bio, gy);

  DrawHud(dc);

  /* баннер «Новый рекорд!» */
  if (g_recordToast > 0) {
    int bw = 280;
    int bx = W / 2 - bw / 2;
    int by = 66;
    FillRectAlpha(dc, bx, by, bw, 40, RGB(20, 12, 34), 0.92f);
    HGDIOBJ op = SelectObject(dc, GetPen(RGB(255, 200, 60), 2, false));
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, bx, by, bx + bw, by + 40);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DrawTextIn(dc, L"\u2605 Новый рекорд!", bx, by, bw, 40, 18, true, RGB(255, 217, 74),
               DT_CENTER | DT_VCENTER);
  }

  DrawOverlay(dc);
  DrawToast(dc);

  for (const Particle& p : g_confetti) {
    FillEllipseC(dc, p.x, p.y, p.r, p.r * 0.6f,
                 Blend(RGB(16, 10, 34), p.c, std::clamp(p.life, 0.0f, 1.0f)));
  }

  SetViewportOrgEx(dc, 0, 0, nullptr);
}

void Present() {
  HDC dc = GetDC(g_hwnd);
  if (g_memDC) BitBlt(dc, 0, 0, W, H, g_memDC, 0, 0, SRCCOPY);
  ReleaseDC(g_hwnd, dc);
}

/* ---------- окно ---------- */

void OnResize() {
  if (!g_hwnd) return;
  RECT rc;
  GetClientRect(g_hwnd, &rc);
  W = std::max(320, (int)(rc.right - rc.left));
  H = std::max(240, (int)(rc.bottom - rc.top));

  if (g_memDC) {
    DeleteDC(g_memDC);
    g_memDC = nullptr;
  }
  if (g_memBmp) {
    DeleteObject(g_memBmp);
    g_memBmp = nullptr;
  }
  HDC hdc = GetDC(g_hwnd);
  g_memDC = CreateCompatibleDC(hdc);
  g_memBmp = CreateCompatibleBitmap(hdc, W, H);
  SelectObject(g_memDC, g_memBmp);
  ReleaseDC(g_hwnd, hdc);

  boy.x = std::max(80.0f, W * 0.22f);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_NCCREATE:
      g_hwnd = hwnd;
      return TRUE;
    case WM_SIZE:
      OnResize();
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC dc = BeginPaint(hwnd, &ps);
      if (g_memDC) BitBlt(dc, 0, 0, W, H, g_memDC, 0, 0, SRCCOPY);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_KEYDOWN:
      if (state == 3) {
        if (wParam == VK_LEFT) {
          ChangeVolume(-0.1f);
          return 0;
        }
        if (wParam == VK_RIGHT) {
          ChangeVolume(0.1f);
          return 0;
        }
        if (wParam == 'M') {
          ToggleMute();
          return 0;
        }
        if (wParam == VK_ESCAPE || wParam == 'S' || wParam == VK_RETURN || wParam == VK_SPACE) {
          state = g_settingsReturn;
          return 0;
        }
        return 0;
      }
      if (state == 6) {
    if (wParam == VK_DOWN) {
      g_achScroll += 36;
      return 0;
    }
    if (wParam == VK_UP) {
      g_achScroll = std::max(0, g_achScroll - 36);
      return 0;
    }
    if (wParam == 'A' || wParam == VK_ESCAPE || wParam == VK_RETURN) {
      state = 0;
      return 0;
    }
    return 0;
  }
  if (wParam == 'A' && (state == 0 || state == 2)) {
    state = 6;
    g_achScroll = 0;
    return 0;
  }
  if (wParam == 'R' && (state == 0 || state == 2)) {
    state = 7;
    g_confirmReset = false;
    g_recordsAnim = 0;
    g_medalSoundPlayed = false;
    return 0;
  }
  if (state == 7) {
    if (g_confirmReset) {
      if (wParam == VK_RETURN) {
        ResetRecords();
        g_confirmReset = false;
      } else if (wParam == VK_ESCAPE) {
        g_confirmReset = false;
        if (BeginSound(1, 150)) PlaySoundObj(sHit);
      }
      return 0;
    }
    if (wParam == 'X') {
      g_confirmReset = true;
      return 0;
    }
    if (wParam == VK_ESCAPE || wParam == 'R') state = 0;
    return 0;
  }
  if (wParam == 'S' && (state == 0 || state == 2)) {
        OpenSettings();
        return 0;
      }
      if (wParam == 'B' && (state == 0 || state == 2)) {
        state = 4;
        g_shopSel = 0;
        return 0;
      }
      if ((state == 0 || state == 2) && wParam >= '1' && wParam <= '4') {
        g_preset = (int)(wParam - '1');
        SavePreset();
        return 0;
      }
      if ((state == 0 || state == 2) && wParam == 'M') {
        int pool = g_achMask == (1 << ACH_COUNT) - 1 ? 4 : 3;
        g_mode = (g_mode + 1) % pool;
        SaveMode();
        return 0;
      }
      if ((state == 0 || state == 2) && wParam == 'D') {
        g_daily = !g_daily;
        return 0;
      }
      if (state == 4) {
        if (g_confirmBuy != -1) {
          if (wParam == VK_RETURN) {
            int idx = g_confirmBuy;
            int before = g_wallet;
            if (idx == -2) {
              g_confirmBuy = -1;
              BuyAllAffordable();
            } else {
              g_confirmBuy = idx;
              TryBuy(idx);
            }
            AfterPurchase(before, idx == -2 ? L"всё доступное" : L"");
          } else if (wParam == VK_ESCAPE) {
            g_confirmBuy = -1;
            if (BeginSound(1, 150)) PlaySoundObj(sHit);
          }
          return 0;
        }
        if (wParam == VK_TAB) {
          SetShopPage((g_shopPage + 1) % 3);
          return 0;
        }
        if (wParam == VK_UP) {
          ShopStep(-1);
          return 0;
        }
        if (wParam == VK_DOWN) {
          ShopStep(1);
          return 0;
        }
        if (wParam == VK_RETURN) {
          int before = g_wallet;
          TryBuy(g_shopSel);
          AfterPurchase(before);
          return 0;
        }
        if (wParam == 'K') {
          if (AffordableAllTotal() >= 200) g_confirmBuy = -2;
          else BuyAllAffordable();
          return 0;
        }
        if (wParam == VK_ESCAPE || wParam == 'B') {
          state = 0;
          return 0;
        }
        return 0;
      }
      if (state == 1 && (wParam == VK_DOWN || wParam == 'S')) {
        g_downHeld = true;
        return 0;
      }
      if (state == 5 && wParam == 'Q') {
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
      }
      if (state == 5 && wParam == 'R') {
        Reset();
        return 0;
      }
      if (state == 5 && wParam == 'S') {
        g_settingsReturn = 5;
        state = 3;
        return 0;
      }
      if (wParam == VK_SPACE || wParam == VK_UP || wParam == 'W' || wParam == VK_RETURN) {
        HandleAction();
        return 0;
      }
      if (wParam == VK_ESCAPE) {
        if (state == 1) {
          state = 5;
        } else if (state == 5) {
          state = 1;
        } else {
          PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;
      }
      break;
    case WM_LBUTTONDOWN:
      g_pressFlash = 8;
      if (state != 1 && BeginSound(0, 60)) PlaySoundObj(sCoin);
      HandleClick((short)LOWORD(lParam), (short)HIWORD(lParam));
      return 0;
    case WM_MOUSEMOVE:
      g_mouseX = (short)LOWORD(lParam);
      g_mouseY = (short)HIWORD(lParam);
      return 0;
    case WM_KEYUP:
      if (wParam == VK_DOWN || wParam == 'S') g_downHeld = false;
      return 0;
    case WM_MOUSEWHEEL: {
      int delta = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
      if (state == 6) {
        g_achScroll = std::max(0, g_achScroll - delta * 36);
        return 0;
      }
      if (state == 4) {
        int steps = std::min(3, std::abs(delta));
        for (int i = 0; i < steps; i++) ShopStep(delta > 0 ? 1 : -1);
        return 0;
      }
      break;
    }
    case WM_KILLFOCUS:
      g_downHeld = false;
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

/* ---------- геймпад (XInput загружается динамически) ---------- */

struct XPAD {
  WORD buttons;
  BYTE leftTrigger;
  BYTE rightTrigger;
  SHORT thumbLX;
  SHORT thumbLY;
  SHORT thumbRX;
  SHORT thumbRY;
};

struct XSTATE {
  DWORD packet;
  XPAD pad;
};

struct XVIBRATION {
  WORD leftMotorSpeed;
  WORD rightMotorSpeed;
};

typedef DWORD(WINAPI* XInputGetStateProc)(DWORD, XSTATE*);
typedef DWORD(WINAPI* XInputSetStateProc)(DWORD, XVIBRATION*);

XInputGetStateProc g_xinputGetState = nullptr;
XInputSetStateProc g_xinputSetState = nullptr;
bool g_xinputTried = false;
WORD g_padPrevButtons = 0;
ULONGLONG g_rumbleUntil = 0;

void Rumble(WORD strength, int ms) {
  if (!g_xinputSetState) return;
  XVIBRATION v = {strength, strength};
  g_xinputSetState(0, &v);
  g_rumbleUntil = GetTickCount64() + (ULONGLONG)ms;
}

void PollGamepad() {
  if (!g_xinputTried) {
    g_xinputTried = true;
    const wchar_t* dlls[3] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
    for (int i = 0; i < 3 && !g_xinputGetState; i++) {
      HMODULE mod = LoadLibraryW(dlls[i]);
      if (!mod) continue;
      FARPROC gs = GetProcAddress(mod, "XInputGetState");
      if (gs) std::memcpy(&g_xinputGetState, &gs, sizeof(g_xinputGetState));
      FARPROC ss = GetProcAddress(mod, "XInputSetState");
      if (ss) std::memcpy(&g_xinputSetState, &ss, sizeof(g_xinputSetState));
    }
  }

  if (g_rumbleUntil && GetTickCount64() > g_rumbleUntil) {
    XVIBRATION off = {0, 0};
    if (g_xinputSetState) g_xinputSetState(0, &off);
    g_rumbleUntil = 0;
  }

  if (!g_xinputGetState) return;

  XSTATE st = {};
  if (g_xinputGetState(0, &st) != 0) {
    g_padPrevButtons = 0;
    g_padDown = false;
    return;
  }

  const WORD PAD_A = 0x1000, PAD_B = 0x2000, PAD_START = 0x0010, PAD_UP = 0x0001,
             PAD_DOWN = 0x0002, PAD_LEFT = 0x0004, PAD_RIGHT = 0x0008;
  WORD b = st.pad.buttons;
  WORD pressed = b & ~g_padPrevButtons;
  g_padPrevButtons = b;

  g_padDown = (b & PAD_DOWN) != 0 || st.pad.thumbLY < -9000;

  /* навигация по магазину */
  if (state == 4) {
    if (pressed & PAD_UP) ShopStep(-1);
    if (pressed & PAD_DOWN) ShopStep(1);
    if (pressed & (PAD_LEFT | PAD_RIGHT)) {
      SetShopPage((g_shopPage + ((pressed & PAD_RIGHT) ? 1 : 2)) % 3);
      Rumble(12000, 60);
    }
  }

  if (state == 6) {
    if (pressed & PAD_UP) g_achScroll = std::max(0, g_achScroll - 36);
    if (pressed & PAD_DOWN) g_achScroll += 36;
  }

  if (pressed & (PAD_A | PAD_START)) {
    if (state == 4) {
      int before = g_wallet;
      TryBuy(g_shopSel);
      AfterPurchase(before);
    } else if (state == 3) {
      state = 0;
    } else {
      HandleAction();
    }
  }
  if (pressed & PAD_B) {
    if (state == 1) {
      state = 5;
    } else if (state == 5) {
      state = 1;
    } else if (state == 3 || state == 4) {
      state = 0;
    }
  }
}

int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
  (void)hPrevInstance;
  (void)pCmdLine;
  (void)nCmdShow;

  SetProcessDPIAware();

  WNDCLASSW wc = {};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = hInstance;
  wc.lpszClassName = L"GoldenChaseWindow";
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
  RegisterClassW(&wc);

  RECT rc = {0, 0, 1280, 720};
  AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
  HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Золотая погоня", WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
                             nullptr, nullptr, hInstance, nullptr);
  if (!hwnd) return 1;

  SetWindowTextW(hwnd, L"Золотая погоня");
  ShowWindow(hwnd, SW_SHOWNORMAL);
  ShowWindow(hwnd, SW_SHOWNORMAL); /* первый вызов может быть проигнорирован из-за STARTUPINFO */
  UpdateWindow(hwnd);
  OnResize();

  LoadBest();
  LoadBestMeters();
  LoadProgress();
  LoadPermanent();
  LoadPreset();
  LoadDaily();
  LoadWeekly();
  LoadAchievements();
  LoadSkins();
  LoadMode();
  LoadShopPage();
  InitStars();
  InitAudio();
  InitMusic();

  /* скрытый бенчмарк: GoldenChase.exe --bench → bench.txt со средним кадром (мс) и источниками звуков */
  if (wcsstr(pCmdLine, L"--bench")) {
    LARGE_INTEGER bf, b0, b1;
    QueryPerformanceFrequency(&bf);
    QueryPerformanceCounter(&b0);
    const int frames = 600;
    for (int i = 0; i < frames; i++) {
      Update(1.0f);
      Render();
      Present();
    }
    QueryPerformanceCounter(&b1);
    double ms = (b1.QuadPart - b0.QuadPart) * 1000.0 / bf.QuadPart / frames;
    std::ofstream bo(std::filesystem::path(ExeDir() + L"\\bench.txt"));
    bo << ms << "\n"
       << "sounds: jump=" << g_sndJumpFile << " coin=" << g_sndCoinFile << " bar=" << g_sndBarFile
       << " hit=" << g_sndHitFile << " death=" << g_sndDeathFile << "\n";
    return 0;
  }

  LARGE_INTEGER freq, prev, now;
  QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&prev);
  float acc = 0;

  MSG msg = {};
  bool running = true;
  while (running) {
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) {
        running = false;
        break;
      }
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    if (!running) break;

    QueryPerformanceCounter(&now);
    float dt = (float)((now.QuadPart - prev.QuadPart) * 60.0 / freq.QuadPart);
    prev = now;
    if (dt > 3) dt = 3;
    PollGamepad();
    {
      /* звук, когда появляется новая доступная покупка */
      int newN = ShopNewCount();
      if (g_lastNewCount >= 0 && newN > g_lastNewCount && BeginSound(4, 600)) PlaySoundObj(sCombo);
      g_lastNewCount = newN;
    }
    /* фиксированный шаг симуляции: одинаково на 30, 60 и 144 Гц */
    acc += dt;
    int steps = 0;
    while (acc >= 1.0f && steps < 3) {
      Update(1.0f);
      acc -= 1.0f;
      steps++;
    }
    if (steps == 3) acc = 0; /* не копим долг после лага */
    if (g_pressFlash > 0) g_pressFlash--;
    if (g_recordsAnim < 30) g_recordsAnim += 1;
    for (size_t i = 0; i < g_confetti.size();) {
      Particle& p = g_confetti[i];
      p.x += p.vx;
      p.y += p.vy;
      p.vy += 0.02f;
      p.life -= 0.004f;
      if (p.life <= 0 || p.y > H + 20) {
        g_confetti.erase(g_confetti.begin() + (long)i);
      } else {
        i++;
      }
    }
    if (state == 7 && !g_medalSoundPlayed && g_recordsAnim >= 20) {
      g_medalSoundPlayed = true;
      bool anyGold = best >= 600 || bestMeters >= 1500 || g_statBestCombo >= 32 ||
                     g_bestGpm >= 1000 || g_statCoins >= 20000 || g_weekBest >= 600;
      if (anyGold && BeginSound(2, 300)) PlaySoundObj(sGem);
    }
    for (size_t i = 0; i < g_shopParts.size();) {
      Particle& p = g_shopParts[i];
      p.x += p.vx;
      p.y += p.vy;
      p.vy += 0.12f;
      p.life -= 0.02f;
      if (p.life <= 0) {
        g_shopParts.erase(g_shopParts.begin() + (long)i);
      } else {
        i++;
      }
    }
    for (size_t i = 0; i < g_floatLabels.size();) {
      FloatLabel& fl = g_floatLabels[i];
      fl.y -= 0.5f;
      fl.life -= 0.015f;
      if (fl.life <= 0) {
        g_floatLabels.erase(g_floatLabels.begin() + (long)i);
      } else {
        i++;
      }
    }
    MusicUpdate();
    Render();
    Present();
    Sleep(1);
  }
  if (g_musicOut) {
    waveOutReset(g_musicOut);
    for (int i = 0; i < MUSIC_BUFFERS; i++) {
      waveOutUnprepareHeader(g_musicOut, &g_musicHdr[i], sizeof(WAVEHDR));
    }
    waveOutClose(g_musicOut);
    g_musicOut = nullptr;
  }
  return 0;
}
