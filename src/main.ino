/*
  DIGGERS: LOST PLACES — expanded Cardputer-Adv prototype
  Board: M5Stack Cardputer-Adv / ESP32-S3 / 240x135
  Library: M5Cardputer

  Controls:
    W/S - forward/back
    A/D - strafe
    J/L - turn (the Cardputer has no dedicated arrow-key cluster)
    M   - map
    E   - interact / collect / open inventory
    Q   - close map or inventory

  World objects are fictional game props. This is a game/simulation, not a
  guide to entering real abandoned structures. Never enter unsafe buildings.
*/

#include <M5Cardputer.h>
#include <math.h>

// Render off-screen, then push one complete frame to avoid LCD tearing/flicker.
M5Canvas canvas(&M5Cardputer.Display);

static const int SW = 240, SH = 135;
static const int MAP_W = 24, MAP_H = 24;
static const float PI_F = 3.14159265f;
static const float FOV = 1.04719755f;

// Larger district layout: roads, fenced industrial blocks and building shells.
const char worldMap[MAP_H][MAP_W + 1] = {
  "########################",
  "#......................#",
  "#..####................#",
  "#..#..#...........####.#",
  "#..#..#...........#..#.#",
  "#..#.##...........#..#.#",
  "#.................#.##.#",
  "#.......#####..........#",
  "#.......#...#..........#",
  "#.......#...#..........#",
  "#.......##.##..........#",
  "#......................#",
  "#......................#",
  "#.............#####....#",
  "#.............#...#....#",
  "#.............#...#....#",
  "#...####......##.##....#",
  "#...#..#...............#",
  "#...#..#...............#",
  "#...#..#...............#",
  "#...#.##...............#",
  "#......................#",
  "#......................#",
  "########################"
};

float px = 2.5f, py = 2.5f, pa = 0.0f;
float stamina = 100.0f;
int money = 120;
bool inventoryOpen = false, mapOpen = false, working = false;
bool hasCrowbar = false, hasPick = false, hasGP5 = false;
uint32_t workStart = 0;
int inventoryTab = 0, selected = 0;
int masksFound[5] = {0, 0, 0, 0, 0};
int scrapCount = 0, filterCount = 0, artifactCount = 0;
int openedShelters = 0;
float depthBuffer[SW];
uint32_t lastFrameAt = 0;
uint32_t toastUntil = 0;
bool toastWasVisible = false;
String toastTitle = "";
String toastLine = "";

uint16_t color565(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}
const uint16_t C_BG = color565(8, 12, 14);
const uint16_t C_PANEL = color565(20, 28, 30);
const uint16_t C_TEXT = color565(220, 224, 205);
const uint16_t C_DIM = color565(105, 120, 112);
const uint16_t C_GREEN = color565(110, 190, 125);
const uint16_t C_ORANGE = color565(210, 145, 70);
const uint16_t C_RED = color565(190, 70, 60);
const uint16_t C_BLUE = color565(85, 145, 185);
const uint16_t C_YELLOW = color565(210, 190, 95);

enum ObjectType { OBJ_SHELTER, OBJ_ABANDONED, OBJ_VENT, OBJ_LOOT };
struct WorldObject {
  float x, y;
  ObjectType type;
  const char* label;
  const char* detail;
  bool found;
  int lootId;
};

// Several locations around the city/industrial edge, plus loot scattered
// outdoors and inside the fictional map.
WorldObject objects[] = {
  {9.5f, 3.5f, OBJ_SHELTER, "BUNKER 01", "Old civil-defence shelter", false, -1},
  {11.5f, 4.5f, OBJ_LOOT, "MASK CASE", "A case near the shelter", false, 0},
  {20.5f, 8.5f, OBJ_ABANDONED, "FACTORY", "Abandoned workshop", false, -1},
  {15.5f, 8.5f, OBJ_VENT, "VENT SHAFT", "Sealed ventilation hatch", false, -1},
  {2.5f, 8.5f, OBJ_LOOT, "FIELD BAG", "A dusty field bag", false, 0},
  {20.5f, 11.5f, OBJ_SHELTER, "BUNKER 02", "Underground shelter entrance", false, -1},
  {21.5f, 12.5f, OBJ_LOOT, "FILTER BAG", "A bag of old filters", false, 2},
  {10.5f, 14.5f, OBJ_ABANDONED, "OLD DEPOT", "Abandoned storage building", false, -1},
  {18.5f, 18.5f, OBJ_LOOT, "WOODEN CRATE", "A forgotten supply crate", false, 1},
  {2.5f, 18.5f, OBJ_LOOT, "RUCKSACK", "A torn backpack", false, 2},
  {20.5f, 20.5f, OBJ_SHELTER, "BUNKER 03", "Remote shelter entrance", false, -1},
  {19.5f, 21.5f, OBJ_LOOT, "PROTECTIVE CASE", "A sealed protective equipment case", false, 0},
  {11.5f, 21.5f, OBJ_LOOT, "METAL BOX", "A rusty metal box", false, 3},
  {2.5f, 12.5f, OBJ_SHELTER, "BUNKER 04", "A buried district shelter", false, -1},
  {22.5f, 4.5f, OBJ_ABANDONED, "PUMP STATION", "An abandoned pump station", false, -1},
  {13.5f, 5.5f, OBJ_LOOT, "DOCUMENT CASE", "A water-damaged document case", false, 3},
  {21.5f, 17.5f, OBJ_LOOT, "SUPPLY CACHE", "A hidden supply cache", false, 1},
  {8.5f, 21.5f, OBJ_LOOT, "FIELD RADIO", "An old field radio", false, 3},
  {12.5f, 2.5f, OBJ_ABANDONED, "CHECKPOINT", "An empty perimeter checkpoint", false, -1},
  {6.5f, 22.5f, OBJ_LOOT, "TOOLBOX", "A mechanic's toolbox", false, 1}
};
const int OBJECT_COUNT = sizeof(objects) / sizeof(objects[0]);

// Loot ids: 0 = GP-5, 1 = filter/scrap, 2 = random mask, 3 = rare find.
const char* maskNames[] = {"GP-5", "GP-7", "SHM-62", "KHOMYAK", "NEREKHTA"};
const char* rarityNames[] = {"COMMON", "UNCOMMON", "RARE", "EPIC", "LEGENDARY"};
const int maskPrices[] = {35, 90, 180, 420, 850};

bool wallAt(float x, float y) {
  int mx = (int)x, my = (int)y;
  if (mx < 0 || my < 0 || mx >= MAP_W || my >= MAP_H) return true;
  return worldMap[my][mx] == '#';
}
bool keyDown(char c, const String& keys) {
  return keys.indexOf(c) >= 0 || keys.indexOf((char)toupper(c)) >= 0;
}
float distanceTo(float x, float y) {
  float dx = x - px, dy = y - py;
  return sqrtf(dx * dx + dy * dy);
}
uint32_t workDuration() {
  if (hasPick) return 8000UL;
  if (hasCrowbar) return 12000UL;
  return 30000UL;
}
int nearestObject(float maxDist) {
  int best = -1;
  float bestD = maxDist;
  for (int i = 0; i < OBJECT_COUNT; ++i) {
    if (objects[i].found) continue;
    float d = distanceTo(objects[i].x, objects[i].y);
    if (d < bestD) { bestD = d; best = i; }
  }
  return best;
}

void drawObjectMarker(int index) {
  WorldObject &o = objects[index];
  float dx = o.x - px, dy = o.y - py;
  float d = sqrtf(dx * dx + dy * dy);
  float angle = atan2f(dy, dx) - pa;
  while (angle > PI_F) angle -= 2 * PI_F;
  while (angle < -PI_F) angle += 2 * PI_F;
  if (fabsf(angle) > FOV * 0.58f || d < 0.45f) return;

  int sx = SW / 2 + (int)(tanf(angle) * (SW / (2.0f * tanf(FOV / 2.0f))));
  int size = (int)(34.0f / (d + 0.25f));
  if (size < 5) size = 5;
  if (size > 25) size = 25;
  if (sx < 4 || sx > SW - 4) return;

  uint16_t c = C_YELLOW;
  if (o.type == OBJ_SHELTER) c = C_BLUE;
  if (o.type == OBJ_ABANDONED) c = C_ORANGE;
  if (o.type == OBJ_VENT) c = C_GREEN;

  int baseY = 68 + (int)(d * 1.2f);
  if (baseY > 103) baseY = 103;
  if (o.type == OBJ_SHELTER) {
    canvas.fillRect(sx - size/2, baseY - size, size, size, color565(32, 48, 55));
    canvas.drawRect(sx - size/2, baseY - size, size, size, c);
    canvas.fillRect(sx - 2, baseY - size/2, 4, size/2, c);
    canvas.drawFastHLine(sx - size/2, baseY - size/2, size, c);
  } else if (o.type == OBJ_ABANDONED) {
    canvas.drawRect(sx - size/2, baseY - size, size, size, c);
    canvas.drawLine(sx - size/2, baseY - size, sx, baseY - size - 4, c);
    canvas.drawLine(sx, baseY - size - 4, sx + size/2, baseY - size, c);
    canvas.drawFastVLine(sx, baseY - size/2, size/2, c);
  } else {
    canvas.fillRect(sx - size/3, baseY - size/2, size*2/3, size/2, c);
    canvas.drawRect(sx - size/3, baseY - size/2, size*2/3, size/2, C_TEXT);
  }
}


// Fast grid-step ray casting. Each screen column stores wall depth so loot
// and location markers are hidden behind walls instead of floating through them.
float castWall(float rayX, float rayY, int &side, float &wallU) {
  int mapX = (int)px, mapY = (int)py;
  float deltaX = fabsf(rayX) < 0.00001f ? 1.0e6f : fabsf(1.0f / rayX);
  float deltaY = fabsf(rayY) < 0.00001f ? 1.0e6f : fabsf(1.0f / rayY);
  int stepX = rayX < 0 ? -1 : 1;
  int stepY = rayY < 0 ? -1 : 1;
  float sideX = (rayX < 0 ? (px - mapX) : (mapX + 1.0f - px)) * deltaX;
  float sideY = (rayY < 0 ? (py - mapY) : (mapY + 1.0f - py)) * deltaY;
  bool hit = false;
  for (int i=0; i<48 && !hit; ++i) {
    if (sideX < sideY) { sideX += deltaX; mapX += stepX; side=0; }
    else { sideY += deltaY; mapY += stepY; side=1; }
    if (mapX < 0 || mapY < 0 || mapX >= MAP_W || mapY >= MAP_H) hit=true;
    else if (worldMap[mapY][mapX] == '#') hit=true;
  }
  float dist = side == 0 ? sideX-deltaX : sideY-deltaY;
  if (dist < 0.08f) dist=0.08f;
  float hitPos = side == 0 ? py + dist*rayY : px + dist*rayX;
  wallU = hitPos - floorf(hitPos);
  return dist;
}

void showToast(const char* title, const char* line) {
  toastTitle = title;
  toastLine = line;
  toastUntil = millis() + 1300;
}

void drawWorld() {
  // Layered sky and ground gradients give the small LCD more depth.
  for (int y=0; y<SH/2; ++y) {
    uint8_t shade = 17 + (uint8_t)(y*0.20f);
    canvas.drawFastHLine(0,y,SW,color565(shade,shade+5,shade+4));
    if ((y & 15) == 0) delay(0);
  }
  for (int y=SH/2; y<SH; ++y) {
    uint8_t shade = 31 + (uint8_t)((y-SH/2)*0.30f);
    canvas.drawFastHLine(0,y,SW,color565(shade+8,shade+5,shade));
    if ((y & 15) == 0) delay(0);
  }

  for (int x=0; x<SW; ++x) {
    // Yield regularly: the full ray-cast frame is drawn during setup as well
    // as loop(), and must not starve the ESP32 task watchdog.
    if ((x & 7) == 0) delay(0);
    float cameraX = 2.0f*x/(float)SW - 1.0f;
    float rayX = cosf(pa) - sinf(pa)*cameraX*tanf(FOV/2.0f);
    float rayY = sinf(pa) + cosf(pa)*cameraX*tanf(FOV/2.0f);
    int side=0;
    float wallU=0;
    float dist=castWall(rayX,rayY,side,wallU);
    depthBuffer[x]=dist;

    int wallH=(int)(SH/(dist+0.05f));
    if(wallH>SH) wallH=SH;
    int top=(SH-wallH)/2;
    int bottom=top+wallH;
    float fog=1.0f/(1.0f+dist*0.16f);
    int base=(int)(112.0f*fog);
    if(side) base=(int)(base*0.76f);
    // Concrete panel seams, vertical stains and a broken stripe.
    int tex=(int)(wallU*12.0f);
    for(int y=top;y<bottom;++y) {
      int band=((y-top)*7)/(wallH+1);
      int variation=((tex==0 || tex==11)?-18:0) + ((band==2)?-9:0);
      int grain=((x*13+y*7)%9==0)?-7:0;
      int v=base+variation+grain;
      if(v<8)v=8;
      if(v>150)v=150;
      uint16_t col=color565((uint8_t)(v*0.78f),(uint8_t)(v*0.84f),(uint8_t)(v*0.78f));
      canvas.drawPixel(x,y,col);
    }
    if(wallH>20) {
      int seam=top+wallH/3;
      canvas.drawPixel(x,seam,color565(25,31,28));
      seam=top+(wallH*2)/3;
      canvas.drawPixel(x,seam,color565(25,31,28));
    }
  }

  // Draw world props with distance scaling and wall-depth occlusion.
  for(int i=0;i<OBJECT_COUNT;++i) {
    if(objects[i].found) continue;
    WorldObject &o=objects[i];
    float dx=o.x-px, dy=o.y-py;
    float d=sqrtf(dx*dx+dy*dy);
    float angle=atan2f(dy,dx)-pa;
    while(angle>PI_F) angle-=2*PI_F;
    while(angle<-PI_F) angle+=2*PI_F;
    if(fabsf(angle)>FOV*0.62f || d<0.45f) continue;
    int sx=SW/2+(int)(tanf(angle)*(SW/(2.0f*tanf(FOV/2.0f))));
    if(sx<2 || sx>=SW-2) continue;
    float corrected=d*cosf(angle);
    if(corrected>depthBuffer[sx]+0.12f) continue;
    int size=(int)(44.0f/(corrected+0.15f));
    if(size<4) size=4;
    if(size>34) size=34;
    int baseY=SH/2+(int)(size*0.45f);
    uint16_t tint=o.type==OBJ_SHELTER?C_BLUE:
                  o.type==OBJ_ABANDONED?C_ORANGE:
                  o.type==OBJ_VENT?C_GREEN:C_YELLOW;
    if(o.type==OBJ_SHELTER) {
      canvas.fillRect(sx-size/2,baseY-size,size,size,color565(35,43,42));
      canvas.drawRect(sx-size/2,baseY-size,size,size,tint);
      canvas.drawFastHLine(sx-size/2,baseY-size/2,size,tint);
      canvas.fillRect(sx-2,baseY-size/2,4,size/2,tint);
    } else if(o.type==OBJ_ABANDONED) {
      canvas.fillRect(sx-size/2,baseY-size,size,size,color565(45,42,34));
      canvas.drawRect(sx-size/2,baseY-size,size,size,tint);
      canvas.drawLine(sx-size/2,baseY-size,sx,baseY-size-5,tint);
      canvas.drawLine(sx,baseY-size-5,sx+size/2,baseY-size,tint);
      canvas.drawFastVLine(sx,baseY-size/2,size/2,tint);
    } else {
      canvas.fillRect(sx-size/3,baseY-size/2,size*2/3,size/2,tint);
      canvas.drawRect(sx-size/3,baseY-size/2,size*2/3,size/2,C_TEXT);
      canvas.drawFastHLine(sx-size/3,baseY-size/2,size*2/3,C_BG);
    }
  }

  // Fixed status bar and center reticle.
  canvas.fillRect(0,0,SW,14,color565(5,8,9));
  canvas.drawFastHLine(0,14,SW,color565(55,67,60));
  canvas.setTextSize(1);
  canvas.setTextColor(C_TEXT);
  canvas.setCursor(4,3);
  canvas.printf("DIGGERS  %d RUB  STAM %d",money,(int)stamina);
  canvas.drawFastHLine(116,67,8,C_TEXT);
  canvas.drawFastVLine(120,63,8,C_TEXT);

  int near=nearestObject(1.65f);
  if(near>=0) {
    canvas.fillRoundRect(6,101,228,31,3,color565(5,9,9));
    canvas.drawRoundRect(6,101,228,31,3,C_GREEN);
    canvas.setTextColor(C_GREEN);
    canvas.setCursor(12,105);
    canvas.print(objects[near].label);
    canvas.setTextColor(C_TEXT);
    canvas.setCursor(12,117);
    if(objects[near].type==OBJ_VENT)
      canvas.print(hasPick?"E OPEN  PICKAXE 8s":(hasCrowbar?"E OPEN  CROWBAR 12s":"E OPEN  NO TOOL 30s"));
    else if(objects[near].type==OBJ_SHELTER) canvas.print("E SEARCH SHELTER");
    else if(objects[near].type==OBJ_ABANDONED) canvas.print("E SEARCH LOCATION");
    else canvas.print("E COLLECT LOOT");
  } else {
    canvas.setTextColor(C_DIM);
    canvas.setCursor(5,122);
    canvas.print("WASD MOVE  J/L TURN  M MAP  E USE");
  }

  if(working) {
    uint32_t elapsed=millis()-workStart;
    int pct=(int)(elapsed*100UL/workDuration());
    if(pct>100)pct=100;
    canvas.fillRoundRect(34,48,172,37,3,color565(5,8,8));
    canvas.drawRoundRect(34,48,172,37,3,C_ORANGE);
    canvas.setTextColor(C_TEXT);
    canvas.setCursor(43,53);
    canvas.print("CUTTING THROUGH SEAL");
    canvas.drawRect(43,68,154,7,C_DIM);
    canvas.fillRect(44,69,pct*152/100,5,C_ORANGE);
  }
  if((int32_t)(toastUntil-millis())>0) {
    canvas.fillRoundRect(24,40,192,40,4,color565(5,9,9));
    canvas.drawRoundRect(24,40,192,40,4,C_GREEN);
    canvas.setTextColor(C_GREEN);
    canvas.setCursor(33,47);
    canvas.print(toastTitle);
    canvas.setTextColor(C_TEXT);
    canvas.setCursor(33,63);
    canvas.print(toastLine);
  }
  canvas.pushSprite(0,0);
}

void drawMap() {
  canvas.fillScreen(C_BG);
  canvas.fillRect(0, 0, SW, 16, color565(4, 8, 9));
  canvas.setTextColor(C_TEXT);
  canvas.setCursor(5, 4);
  canvas.print("CITY MAP  [M/Q BACK]");
  const int cell = 4, ox = 4, oy = 23;
  for (int y = 0; y < MAP_H; ++y) {
    for (int x = 0; x < MAP_W; ++x) {
      uint16_t c = worldMap[y][x] == '#' ? color565(70, 77, 72) : color565(19, 29, 27);
      canvas.fillRect(ox+x*cell, oy+y*cell, cell-1, cell-1, c);
    }
  }
  // Locations are shown even before discovery, so the player can plan a route.
  for (int i = 0; i < OBJECT_COUNT; ++i) {
    int x = ox + (int)objects[i].x * cell;
    int y = oy + (int)objects[i].y * cell;
    uint16_t c = objects[i].type == OBJ_SHELTER ? C_BLUE :
                 objects[i].type == OBJ_ABANDONED ? C_ORANGE :
                 objects[i].type == OBJ_VENT ? C_GREEN : C_YELLOW;
    canvas.fillRect(x-2, y-2, 5, 5, objects[i].found ? C_DIM : c);
  }
  int pxm = ox + (int)px*cell, pym = oy + (int)py*cell;
  canvas.fillCircle(pxm, pym, 3, C_TEXT);
  canvas.drawLine(pxm, pym, pxm+(int)(cosf(pa)*5), pym+(int)(sinf(pa)*5), C_RED);

  canvas.setTextColor(C_BLUE);
  canvas.setCursor(108, 25); canvas.print("B  BUNKER");
  canvas.setTextColor(C_ORANGE);
  canvas.setCursor(108, 39); canvas.print("H  ABANDONED");
  canvas.setTextColor(C_GREEN);
  canvas.setCursor(108, 53); canvas.print("V  VENT SHAFT");
  canvas.setTextColor(C_YELLOW);
  canvas.setCursor(108, 67); canvas.print("*  LOOT");
  canvas.setTextColor(C_TEXT);
  canvas.setCursor(108, 91); canvas.printf("SHELTERS:%d/4", openedShelters);
  canvas.setCursor(108, 104); canvas.printf("SCRAP:%d", scrapCount);
  canvas.setTextColor(C_DIM);
  canvas.setCursor(108, 119); canvas.print("M/Q: CLOSE");
  canvas.pushSprite(0, 0);
}

void drawInventory() {
  canvas.fillScreen(C_BG);
  canvas.fillRect(0, 0, SW, 17, color565(4, 8, 9));
  canvas.setTextColor(C_TEXT);
  canvas.setCursor(5, 5);
  canvas.print("BACKPACK");
  const char* tabs[] = {"GEAR", "SELL", "TOOLS"};
  for (int i=0; i<3; ++i) {
    int x=5+i*78; uint16_t c=(inventoryTab==i)?C_GREEN:C_DIM;
    canvas.drawRoundRect(x,22,70,15,2,c);
    canvas.setTextColor(c);
    canvas.setCursor(x+7,26); canvas.print(tabs[i]);
  }
  canvas.setTextColor(C_TEXT);
  if (inventoryTab==0) {
    canvas.setCursor(8,45); canvas.printf("MASKS: %d  GP-5 EQUIPPED:%s", masksFound[0]+masksFound[1]+masksFound[2]+masksFound[3]+masksFound[4], hasGP5?"YES":"NO");
    canvas.setCursor(8,61); canvas.printf("SCRAP: %d   FILTERS: %d", scrapCount, filterCount);
    canvas.setCursor(8,77); canvas.printf("ARTIFACTS: %d", artifactCount);
    canvas.setCursor(8,93); canvas.printf("TOOLS: %s %s",hasCrowbar?"CROWBAR":"-",hasPick?"PICKAXE":"-");
  } else if (inventoryTab==1) {
    canvas.setCursor(8,45); canvas.print("SELL COLLECTED FINDS");
    canvas.setCursor(8,62); canvas.printf("SCRAP x%d  +%d RUB",scrapCount,scrapCount*12);
    canvas.setCursor(8,77); canvas.printf("FILTERS x%d  +%d RUB",filterCount,filterCount*15);
    canvas.setCursor(8,92); canvas.printf("ARTIFACTS x%d +%d RUB",artifactCount,artifactCount*80);
    canvas.setTextColor(C_GREEN);
    canvas.setCursor(8,111); canvas.print("E: SELL ALL FINDS");
  } else {
    canvas.setCursor(8,45); canvas.print("TOOLS SHOP");
    canvas.setCursor(8,62); canvas.print("CROWBAR   80 RUB");
    canvas.setCursor(8,76); canvas.print("PICKAXE  110 RUB");
    canvas.setCursor(8,90); canvas.print("GP-5 MASK 35 RUB");
    canvas.setTextColor(C_GREEN);
    canvas.setCursor(8,111); canvas.print("W/S SELECT  E BUY");
  }
  int cursorY=61+(selected%3)*14;
  canvas.fillTriangle(218,cursorY,218,cursorY+8,226,cursorY+4,C_ORANGE);
  canvas.setTextColor(C_DIM);
  canvas.setCursor(174,5); canvas.printf("%d RUB",money);
  canvas.setCursor(8,126); canvas.print("A/D TAB  W/S SELECT  Q BACK");
  canvas.pushSprite(0, 0);
}

void awardLoot(int id) {
  int roll = random(100);
  if (id == 0) {
    if (roll < 65) { masksFound[0]++; hasGP5=true; }
    else { filterCount++; }
  } else if (id == 1) {
    scrapCount += 1 + random(3);
    if (roll < 35) filterCount++;
  } else if (id == 2) {
    int m = roll < 45 ? 0 : roll < 72 ? 1 : roll < 90 ? 2 : roll < 98 ? 3 : 4;
    masksFound[m]++;
    if (m==0) hasGP5=true;
  } else {
    if (roll < 55) { artifactCount++; }
    else if (roll < 85) { masksFound[2]++; }
    else { masksFound[3]++; }
  }
}

void completeVent(int idx) {
  working=false;
  objects[idx].found=true;
  scrapCount += 2;
  if (random(100)<45) { masksFound[0]++; hasGP5=true; }
  showToast("VENT OPENED","Scrap x2 added to backpack");
}

void interact(int idx) {
  WorldObject &o=objects[idx];
  if (o.type==OBJ_VENT) {
    if (!working) { working=true; workStart=millis(); }
    return;
  }
  if (o.type==OBJ_LOOT) {
    awardLoot(o.lootId);
    o.found=true;
    showToast("FOUND SOMETHING",o.label);
    return;
  }
  // Shelters and abandoned places are searchable game locations. Searching
  // grants a random loot roll and marks the location explored.
  if (o.type==OBJ_SHELTER) openedShelters++;
  awardLoot(o.type==OBJ_SHELTER ? 3 : 2);
  o.found=true;
  showToast(o.type==OBJ_SHELTER?"SHELTER SEARCHED":"PLACE SEARCHED",o.label);
}

void handleInventory(const String& keys) {
  if (keyDown('q',keys)) { inventoryOpen=false; return; }
  if (keyDown('a',keys)) inventoryTab=(inventoryTab+2)%3;
  if (keyDown('d',keys)) inventoryTab=(inventoryTab+1)%3;
  if (keyDown('w',keys)) selected=(selected+2)%3;
  if (keyDown('s',keys)) selected=(selected+1)%3;
  if (keyDown('e',keys)) {
    if (inventoryTab==1) {
      money += scrapCount*12 + filterCount*15 + artifactCount*80;
      scrapCount=filterCount=artifactCount=0;
    } else if (inventoryTab==2) {
      if (selected==0 && !hasCrowbar && money>=80) { money-=80; hasCrowbar=true; }
      else if (selected==1 && !hasPick && money>=110) { money-=110; hasPick=true; }
      else if (selected==2 && !hasGP5 && money>=35) { money-=35; hasGP5=true; }
    }
  }
  drawInventory();
}

void setup() {
  auto cfg=M5.config();
  M5Cardputer.begin(cfg,true);
  M5Cardputer.Display.setRotation(1);
  // Keep the LCD backlight fixed; do not leave it at a changing/default level.
  // Keep the backlight at a moderate fixed level to reduce power draw.
  M5Cardputer.Display.setBrightness(110);
  M5Cardputer.Display.fillScreen(C_BG);
  canvas.setTextSize(1);
  canvas.setColorDepth(16);
  if (!canvas.createSprite(M5Cardputer.Display.width(), M5Cardputer.Display.height())) {
    M5Cardputer.Display.fillScreen(TFT_BLACK);
    M5Cardputer.Display.setTextColor(TFT_RED, TFT_BLACK);
    M5Cardputer.Display.drawString("DIGGERS: NO RAM", 8, 8);
    while (true) delay(1000);
  }
  canvas.fillScreen(C_BG);
  randomSeed((uint32_t)esp_random());
  drawWorld();
}

void loop() {
  M5Cardputer.update();

  // Read held keys every pass. isChange() is reserved for one-shot actions;
  // this lets movement stay smooth without repeatedly triggering E or M.
  const bool keyChanged=M5Cardputer.Keyboard.isChange();
  String keys;
  if(M5Cardputer.Keyboard.isPressed()) {
    auto ks=M5Cardputer.Keyboard.keysState();
    for(char key:ks.word) keys+=key;
  }

  if(mapOpen) {
    if(keyChanged && (keyDown('m',keys)||keyDown('q',keys))) {
      mapOpen=false;
      drawWorld();
    }
    return;
  }
  if(inventoryOpen) {
    if(keyChanged) {
      handleInventory(keys);
      if(!inventoryOpen) drawWorld();
    }
    return;
  }

  if(keyChanged && keyDown('m',keys)) {
    mapOpen=true;
    drawMap();
    return;
  }
  if(keyChanged && keyDown('e',keys)) {
    int n=nearestObject(1.65f);
    if(n>=0) interact(n);
    else {
      inventoryOpen=true;
      inventoryTab=0;
      selected=0;
      drawInventory();
      return;
    }
  }

  int vent=-1;
  for(int i=0;i<OBJECT_COUNT;++i) {
    if(objects[i].type==OBJ_VENT && !objects[i].found) { vent=i; break; }
  }
  if(working && vent>=0 && millis()-workStart>=workDuration()) {
    completeVent(vent);
  }

  uint32_t now=millis();
  float dt=(now-lastFrameAt)/1000.0f;
  if(dt>0.08f) dt=0.08f;
  bool moving=keyDown('w',keys)||keyDown('s',keys)||keyDown('a',keys)||
              keyDown('d',keys)||keyDown('j',keys)||keyDown('l',keys);
  if(moving) {
    float step=2.25f*dt;
    if(keyDown('w',keys)) {
      float nx=px+cosf(pa)*step, ny=py+sinf(pa)*step;
      if(!wallAt(nx,py))px=nx;
      if(!wallAt(px,ny))py=ny;
    }
    if(keyDown('s',keys)) {
      float nx=px-cosf(pa)*step, ny=py-sinf(pa)*step;
      if(!wallAt(nx,py))px=nx;
      if(!wallAt(px,ny))py=ny;
    }
    if(keyDown('a',keys)) {
      float nx=px+cosf(pa-PI_F/2)*step, ny=py+sinf(pa-PI_F/2)*step;
      if(!wallAt(nx,py))px=nx;
      if(!wallAt(px,ny))py=ny;
    }
    if(keyDown('d',keys)) {
      float nx=px+cosf(pa+PI_F/2)*step, ny=py+sinf(pa+PI_F/2)*step;
      if(!wallAt(nx,py))px=nx;
      if(!wallAt(px,ny))py=ny;
    }
    if(keyDown('j',keys))pa-=2.1f*dt;
    if(keyDown('l',keys))pa+=2.1f*dt;
  }

  bool toastVisible=(int32_t)(toastUntil-now)>0;
  bool shouldDraw=moving||working||toastVisible||toastWasVisible||keyChanged;
  // Render complete frames at a steady ~25 FPS while the scene changes.
  // Do not clear the physical LCD between frames: the off-screen canvas is
  // updated first and transferred as one image, keeping the backlight fixed.
  if(shouldDraw && now-lastFrameAt>=40) {
    lastFrameAt=now;
    drawWorld();
    toastWasVisible=toastVisible;
  }
  delay(2);
}
