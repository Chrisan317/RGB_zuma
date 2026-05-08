#include <Arduino.h>
#include <FastLED.h>

// ================= 硬體接腳設定 =================
#define NUM_LEDS 32       // 燈條總LED數量 (建議先設30，方便在序列埠觀看)
#define LED_PIN 8         // RGB燈條資料線 (ESP32-C3 的 GPIO8)

// 大按鍵模組接腳 (使用內部上拉電阻，按下時為 LOW)
#define BTN_RED_PIN 3
#define BTN_YEL_PIN 4
#define BTN_GRN_PIN 5
#define BTN_BLU_PIN 6

// ================= 遊戲常數與狀態 =================
CRGB leds[NUM_LEDS];

// 定義顏色代碼
enum ColorType { RED = 0, YELLOW = 1, GREEN = 2, BLUE = 3 };
CRGB colorValues[4] = {CRGB::Red, CRGB::Yellow, CRGB::Green, CRGB::Blue};
char colorChars[4]  = {'R', 'Y', 'G', 'B'}; // 序列埠顯示大寫代表敵人
char bulletChars[4] = {'r', 'y', 'g', 'b'}; // 序列埠顯示小寫代表子彈

// 敵人 (逼近的五個燈)
struct Enemy {
  int pos;         // 最前端(靠近玩家)的位置 index
  ColorType c[5];  // 顏色陣列 (c[0] 是最前端)
  int size;        // 剩餘長度 (最高5，被消滅遞減)
} enemy;

// 子彈 (玩家發射的燈)
struct Bullet {
  int pos;
  ColorType c;
  bool active;
} bullet;

// 計時器與速度
unsigned long lastEnemyMove = 0;
int enemySpeed = 1000; // 敵人移動速度 (初始 1秒/格)
unsigned long lastBulletMove = 0;
int bulletSpeed = 50;  // 子彈移動速度 (50毫秒/格)

// 按鍵狀態防彈跳
int btnPins[4] = {BTN_RED_PIN, BTN_YEL_PIN, BTN_GRN_PIN, BTN_BLU_PIN};
bool lastBtnState[4] = {HIGH, HIGH, HIGH, HIGH};

int wave = 1; // 關卡波數
bool gameOver = false;
bool needsRender = true; // 控制序列埠更新，避免洗畫面

// ================= 函數宣告 =================

// 產生新的敵人
void spawnEnemy(int tailPos) {
  enemy.size = 5;
  // 新的頭部位置：從尾巴往前算4格
  enemy.pos = tailPos - 4; 
  
  if (enemy.pos <= 0) {
    gameOver = true;
    return;
  }

  // 隨機產生5個顏色
  for (int i = 0; i < 5; i++) {
    enemy.c[i] = (ColorType)random(0, 4);
  }
  
  // 每次產生新敵人，速度加快 100ms (最快 200ms一格)
  enemySpeed = max(200, enemySpeed - 100);
  needsRender = true;
}

// 序列埠畫面渲染
// 序列埠畫面渲染
void renderSerialMonitor() {
  char displayStr[NUM_LEDS + 1];
  memset(displayStr, '-', NUM_LEDS); // 填滿空白 '-'
  displayStr[NUM_LEDS] = '\0';

  // 畫敵人
  for (int i = 0; i < enemy.size; i++) {
    int ledIndex = enemy.pos + i;
    if (ledIndex >= 0 && ledIndex < NUM_LEDS) {
      displayStr[ledIndex] = colorChars[enemy.c[i]];
    }
  }

  // 畫子彈 (會覆蓋該位置的 '-' )
  if (bullet.active && bullet.pos < NUM_LEDS) {
    displayStr[bullet.pos] = bulletChars[bullet.c];
  }

  // 改用 println 換行，確保 PlatformIO 監控視窗一定會印出來
  Serial.print("[玩家] ");
  Serial.print(displayStr);
  Serial.print(" [末端] | Wave: ");
  Serial.println(wave); 
}

// 實體LED燈條渲染
void renderLEDs() {
  FastLED.clear();
  
  // 畫敵人
  for (int i = 0; i < enemy.size; i++) {
    int ledIndex = enemy.pos + i;
    if (ledIndex >= 0 && ledIndex < NUM_LEDS) {
      leds[ledIndex] = colorValues[enemy.c[i]];
    }
  }

  // 畫子彈
  if (bullet.active && bullet.pos < NUM_LEDS) {
    leds[bullet.pos] = colorValues[bullet.c];
  }

  FastLED.show();
}

void setup() {
  Serial.begin(115200);
  randomSeed(analogRead(0));

  // 初始化 LED
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, NUM_LEDS);
  FastLED.setBrightness(100); // 避免過亮

  // 初始化按鍵
  for (int i = 0; i < 4; i++) {
    pinMode(btnPins[i], INPUT_PULLUP);
  }

  Serial.println("\n=== RGB 防守射擊遊戲開始 ===");
  Serial.println("大寫 R,Y,G,B 代表敵人");
  Serial.println("小寫 r,y,g,b 代表你的子彈\n");

  // 遊戲開始，敵人在最末端產生
  bullet.active = false;
  spawnEnemy(NUM_LEDS - 1);
}

void loop() {
  if (gameOver) {
    Serial.println("\n\n[!!! 遊戲結束 !!!] 敵人碰到你了！");
    // LED 閃爍紅色警告
    fill_solid(leds, NUM_LEDS, CRGB::Red);
    FastLED.show();
    delay(500);
    FastLED.clear();
    FastLED.show();
    delay(500);
    return; // 停止運作
  }

  // 1. 偵測按鍵發射子彈
  for (int i = 0; i < 4; i++) {
    bool currentState = digitalRead(btnPins[i]);
    // 偵測按下瞬間 (HIGH 變 LOW)
    if (currentState == LOW && lastBtnState[i] == HIGH) {
      if (!bullet.active) { // 畫面上沒有子彈時才能發射
        bullet.active = true;
        bullet.pos = 0;     // 從玩家端出發
        bullet.c = (ColorType)i;
        needsRender = true;
      }
    }
    lastBtnState[i] = currentState;
  }

  // 2. 移動子彈
  if (bullet.active && (millis() - lastBulletMove > bulletSpeed)) {
    lastBulletMove = millis();
    bullet.pos++;
    
    // 子彈飛出界
    if (bullet.pos >= NUM_LEDS) {
      bullet.active = false; 
    }
    needsRender = true;
  }

  // 3. 移動敵人
  if (enemy.size > 0 && (millis() - lastEnemyMove > enemySpeed)) {
    lastEnemyMove = millis();
    enemy.pos--; // 往前端逼近
    
    // 如果敵人的頭碰到 0 (玩家位置)
    if (enemy.pos <= 0) {
      gameOver = true;
    }
    needsRender = true;
  }

  // 4. 碰撞偵測 (當子彈碰到或超越敵人的頭部)
  if (bullet.active && enemy.size > 0 && bullet.pos >= enemy.pos) {
    if (bullet.c == enemy.c[0]) {
      // 顏色相同：擊中！
      bullet.active = false;
      enemy.size--; // 敵人長度-1
      enemy.pos++;  // 因為最前端的被消滅了，位置往後退一格

      // 陣列顏色往前移
      for (int i = 0; i < 4; i++) {
        enemy.c[i] = enemy.c[i + 1];
      }

      // 如果五個燈都被消滅了
      if (enemy.size == 0) {
        wave++;
        spawnEnemy(enemy.pos); 
      }
    } else {
      // 顏色錯誤：子彈無效並消失
      bullet.active = false; 
    }
    needsRender = true;
  }

  // 5. 更新畫面 (修正這裡的邏輯)
  if (needsRender) {
    renderSerialMonitor(); // 先印文字
    renderLEDs();          // 再推播實體 LED
    needsRender = false;   // 兩者都更新完後，才把標記設為 false
  }
}