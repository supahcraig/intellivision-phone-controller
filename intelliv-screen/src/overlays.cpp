#include "overlays.h"
#include <LittleFS.h>
#include <cJSON.h>

static bool readFloats(cJSON* arr, float* out, int n) {
  if (!cJSON_IsArray(arr) || cJSON_GetArraySize(arr) != n) return false;
  for (int i = 0; i < n; i++) {
    cJSON* v = cJSON_GetArrayItem(arr, i);
    if (!cJSON_IsNumber(v)) return false;
    out[i] = (float)v->valuedouble;
  }
  return true;
}

bool loadOverlayIndex(std::vector<Overlay>& db) {
  db.clear();
  File f = LittleFS.open("/index.json", "r");
  if (!f) { Serial.println("overlays: /index.json missing"); return false; }
  String text = f.readString();
  f.close();
  cJSON* root = cJSON_Parse(text.c_str());
  if (!root) { Serial.println("overlays: index.json does not parse"); return false; }
  cJSON* games = cJSON_GetObjectItem(root, "games");
  cJSON* g;
  cJSON_ArrayForEach(g, games) {
    Overlay o;
    cJSON* titles = cJSON_GetObjectItem(g, "titles");
    cJSON* t;
    cJSON_ArrayForEach(t, titles) if (cJSON_IsString(t)) o.titles.push_back(t->valuestring);
    cJSON* file = cJSON_GetObjectItem(g, "file");
    cJSON* side = cJSON_GetObjectItem(g, "side_file");
    cJSON* w = cJSON_GetObjectItem(g, "w");
    cJSON* h = cJSON_GetObjectItem(g, "h");
    cJSON* grid = cJSON_GetObjectItem(g, "grid");
    if (o.titles.empty() || !cJSON_IsString(file) || !cJSON_IsNumber(w) || !cJSON_IsNumber(h) || !grid) continue;
    if (!readFloats(cJSON_GetObjectItem(grid, "cols"), o.grid.cols, 4) ||
        !readFloats(cJSON_GetObjectItem(grid, "rows"), o.grid.rows, 5)) continue;
    o.file = String("/") + file->valuestring;
    o.sideFile = cJSON_IsString(side) ? String("/") + side->valuestring : String();
    o.w = (uint16_t)w->valueint;
    o.h = (uint16_t)h->valueint;
    db.push_back(o);
  }
  cJSON_Delete(root);
  Serial.printf("overlays: %u cards loaded\n", (unsigned)db.size());
  return !db.empty();
}
