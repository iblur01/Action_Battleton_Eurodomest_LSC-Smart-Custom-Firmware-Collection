#pragma once
#include "esphome.h"

// Helpers des effets : barre (SM16703P, ordre GRB gere par le driver) et pied (RGBW).
// Hypothese : LED d'indice 0 = bas de la barre (a verifier sur la lampe).
namespace bar {

using esphome::Color;
using esphome::light::AddressableLight;

static const int MAXN = 128;  // shortcut: 128 LED max pour les effets a etat, a augmenter si la barre est rallongee

// 16 couleurs nommees, meme ordre que les options des selects "Couleur N" du YAML.
static const uint8_t NAMED[16][3] = {
    {255, 147, 41},  // Blanc chaud
    {255, 255, 255}, // Blanc
    {255, 0, 0},     // Rouge
    {255, 100, 0},   // Orange
    {255, 200, 0},   // Jaune
    {128, 255, 0},   // Vert citron
    {0, 255, 0},     // Vert
    {0, 255, 170},   // Turquoise
    {0, 255, 255},   // Cyan
    {0, 128, 255},   // Bleu ciel
    {0, 0, 255},     // Bleu
    {128, 0, 255},   // Violet
    {255, 0, 255},   // Magenta
    {255, 0, 128},   // Rose
    {180, 0, 0},     // Rouge profond
    {0, 0, 0},       // Eteint
};

inline Color named(size_t idx) {
  if (idx > 15) idx = 0;
  return Color(NAMED[idx][0], NAMED[idx][1], NAMED[idx][2]);
}

inline Color lerp(Color a, Color b, float t) {
  return Color((uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t), (uint8_t)(a.b + (b.b - a.b) * t));
}

inline Color scale(Color c, float f) {
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  return Color((uint8_t)(c.r * f), (uint8_t)(c.g * f), (uint8_t)(c.b * f));
}

inline Color add(Color a, Color b) {
  return Color(min(255, a.r + b.r), min(255, a.g + b.g), min(255, a.b + b.b));
}

inline Color hsv(float h, float s, float v) {  // h en [0,1[
  float r, g, b;
  int i = (int) (h * 6.0f);
  float f = h * 6.0f - i, p = v * (1 - s), q = v * (1 - f * s), t = v * (1 - (1 - f) * s);
  switch (i % 6) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
  }
  return Color((uint8_t) (r * 255), (uint8_t) (g * 255), (uint8_t) (b * 255));
}

// noir -> rouge sombre -> orange -> jaune -> blanc chaud, t dans [0,1]
inline Color heat_color(float t) {
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  float r = fminf(1.0f, t * 2.5f);
  float g = t < 0.4f ? 0 : fminf(1.0f, (t - 0.4f) * 2.2f);
  float b = t < 0.85f ? 0 : (t - 0.85f) * 2.0f;
  return Color((uint8_t) (r * 255), (uint8_t) (g * 255), (uint8_t) (b * 255));
}

// ---------------------------------------------------------------- vitesse / temps
// Slider 1..100, courbe exponentielle : 1 = un cycle / 5 min, 50 = ~18 s, 100 = 1 cycle / s.
inline float rate(float v) { return 0.0033f * powf(300.0f, (v - 1.0f) / 99.0f); }
// Evenements aleatoires par seconde (etincelles, eclairs...) : 0.05 .. 10.
inline float events(float v) { return 0.05f * powf(200.0f, (v - 1.0f) / 99.0f); }

// Une horloge par lumiere : la vitesse change sans faire sauter l'animation.
struct Clock {
  uint32_t last = 0;
  float ph = 0;  // phase cumulee, en cycles [0,1[
  float dt = 0;  // secondes depuis le dernier appel
};
static Clock bar_clk, pied_clk;

inline void tick(Clock &c, float v) {
  uint32_t now = millis();
  if (c.last == 0) c.last = now;
  c.dt = (now - c.last) * 0.001f;
  if (c.dt > 0.5f) c.dt = 0.5f;
  c.last = now;
  c.ph += c.dt * rate(v);
  c.ph -= floorf(c.ph);
}

inline float decay(float dt, float half_life) { return powf(0.5f, dt / half_life); }
inline int nleds(AddressableLight &it) { return it.size() > MAXN ? MAXN : it.size(); }

// ---------------------------------------------------------------- cheminee et flammes

// Feu "Fire2012". Le temps de simulation suit le curseur (5 a 45 pas/s).
inline void fire_step(float *heat, int n, int cooling, int sparking) {
  int cd = (cooling * 10) / n + 2;
  for (int i = 0; i < n; i++) {
    int r = random(0, cd);
    heat[i] = heat[i] > r ? heat[i] - r : 0;
  }
  for (int k = n - 1; k >= 2; k--) heat[k] = (heat[k - 1] + heat[k - 2] + heat[k - 2]) / 3;
  if (random(255) < sparking) {
    int y = random(7);
    heat[y] = fminf(255.0f, heat[y] + random(160, 255));
  }
}

// cooling : plus grand = flammes plus courtes ; sparks : etincelles blanches en haut (feu de camp)
inline void fire(AddressableLight &it, Clock &c, float v, int cooling, int sparking, bool sparks) {
  static float heat[MAXN], sp[MAXN], acc = 0;
  int n = nleds(it);
  acc += c.dt * (5.0f + 40.0f * (v - 1.0f) / 99.0f);
  while (acc >= 1.0f) {
    acc -= 1.0f;
    fire_step(heat, n, cooling, sparking);
  }
  float k = decay(c.dt, 0.15f);
  float e = sparks ? events(v) * c.dt * 2.0f : 0;
  if (e > 0 && esphome::random_float() < e) sp[n / 3 + random(0, n - n / 3)] = 1.0f;
  for (int i = 0; i < n; i++) {
    sp[i] *= k;
    Color col = heat_color(heat[i] / 255.0f);
    if (sparks) col = add(col, scale(Color(255, 220, 120), sp[i]));
    it[i] = col;
  }
}

// Enveloppe continue pour les braises mourantes : remontee sur 10 % du cycle puis extinction douce.
inline float dying(float ph) {
  float g = ph < 0.1f ? ph / 0.1f : 1.0f - (ph - 0.1f) / 0.9f;
  return 0.1f + 0.9f * g * g;
}

// Braises : lueur de fond qui respire + gerbes aleatoires qui s'eteignent.
// fade = 1 : cheminee normale ; fade < 1 : braises mourantes.
inline void fireplace(AddressableLight &it, Clock &c, float v, float fade) {
  static float em[MAXN];
  int n = nleds(it);
  float k = decay(c.dt, 0.6f);
  for (int i = 0; i < n; i++) em[i] *= k;
  if (esphome::random_float() < events(v) * c.dt * 3.0f * fade) {
    int pos = random(0, n);
    float a = 0.5f + 0.5f * esphome::random_float();
    for (int d = -4; d <= 4; d++) {
      int j = pos + d;
      if (j >= 0 && j < n) em[j] = fmaxf(em[j], a * (1.0f - fabsf((float) d) / 5.0f));
    }
  }
  for (int i = 0; i < n; i++) {
    float base = 0.12f + 0.06f * sinf(6.2831853f * (c.ph * 3.0f + i * 0.37f));
    it[i] = heat_color((base + em[i] * 0.8f) * fade);
  }
}

// Bougie : une flamme en bas de la barre, le reste eteint.
inline void candle(AddressableLight &it, Clock &c, float v) {
  static float fl = 0.5f;
  int n = it.size();
  float len = fmaxf(6.0f, n * 0.12f);
  fl += (esphome::random_float() - fl) * fminf(1.0f, c.dt * (3.0f + 8.0f * v / 100.0f));
  float h = len * (0.55f + 0.45f * fl);
  for (int i = 0; i < n; i++) {
    if (i < h) {
      float t = 1.0f - i / h;
      it[i] = heat_color(0.3f + 0.7f * t * (0.7f + 0.3f * fl));
    } else {
      it[i] = Color::BLACK;
    }
  }
}

// Lave : grosses poches qui montent et descendent.
inline void lava(AddressableLight &it, Clock &c) {
  int n = it.size();
  for (int i = 0; i < n; i++) {
    float x = (float) i / n;
    float t = 0.45f + 0.25f * sinf(6.2831853f * (x * 1.3f + c.ph)) + 0.25f * sinf(6.2831853f * (x * 2.7f - c.ph));
    it[i] = heat_color(t * 0.9f);
  }
}

// ---------------------------------------------------------------- animations

// Meteores : deux traines qui tombent le long de la barre.
inline void meteors(AddressableLight &it, Clock &c, Color col) {
  int n = it.size();
  float trail = n * 0.25f;
  for (int i = 0; i < n; i++) {
    float b = 0;
    for (int k = 0; k < 2; k++) {
      float q = c.ph + k * 0.5f;
      q -= floorf(q);
      float d = i - (n - q * (n + trail));
      if (d < 0 && d > -1) b = fmaxf(b, 1 + d);  // bord d'attaque lisse : pas d'apparition brutale
      else if (d >= 0 && d < trail) b = fmaxf(b, (1 - d / trail) * (1 - d / trail));
    }
    it[i] = scale(col, b);
  }
}

// Scanner (Cylon / KITT) : un point qui fait l'aller-retour.
inline void scanner(AddressableLight &it, Clock &c, Color col) {
  int n = it.size();
  float t = c.ph * 2.0f;
  if (t > 1.0f) t = 2.0f - t;
  float pos = t * (n - 1), w = fmaxf(3.0f, n * 0.08f);
  for (int i = 0; i < n; i++) {
    float b = fmaxf(0.0f, 1.0f - fabsf(i - pos) / w);
    it[i] = scale(col, b * b);
  }
}

// Scintillement : etoiles aleatoires qui s'allument et s'eteignent.
inline void twinkle(AddressableLight &it, Clock &c, float v, Color col) {
  static float tw[MAXN];
  int n = nleds(it);
  float k = decay(c.dt, 0.4f), e = events(v) * c.dt * 10.0f;
  while (e > 0) {
    if (esphome::random_float() < fminf(e, 1.0f)) tw[random(0, n)] = 1.0f;
    e -= 1.0f;
  }
  for (int i = 0; i < n; i++) {
    tw[i] *= k;
    it[i] = scale(col, 0.03f + tw[i]);
  }
}

// Pluie / Matrix : gouttes vertes qui descendent a des vitesses differentes.
inline void matrix(AddressableLight &it, Clock &c) {
  static Color buf[MAXN];
  int n = nleds(it);
  float tail = n * 0.3f;
  const Color green(0, 255, 70), head(180, 255, 200);
  for (int i = 0; i < n; i++) buf[i] = Color::BLACK;
  for (int k = 0; k < 6; k++) {
    float q = c.ph * (float) (1 + k % 3) + k * 0.37f;  // multiples entiers : boucle sans saut
    q -= floorf(q);
    float pos = n - q * (n + tail);
    for (int i = 0; i < n; i++) {
      float d = i - pos;
      if (d <= -1 || d >= tail) continue;
      float x = 1 - d / tail;
      Color col = d < 0 ? scale(head, 1 + d) : (d < 1.5f ? head : scale(green, x * x));
      buf[i] = Color(max(buf[i].r, col.r), max(buf[i].g, col.g), max(buf[i].b, col.b));
    }
  }
  for (int i = 0; i < n; i++) it[i] = buf[i];
}

// Feux d'artifice : gerbes colorees aleatoires qui s'eteignent.
inline void fireworks(AddressableLight &it, Clock &c, float v) {
  static float fr[MAXN], fg[MAXN], fb[MAXN];
  int n = nleds(it);
  float k = decay(c.dt, 0.25f);
  if (esphome::random_float() < events(v) * c.dt * 1.5f) {
    int pos = random(0, n), w = 2 + random(0, 4);
    Color col = hsv(esphome::random_float(), 1.0f, 1.0f);
    for (int d = -w; d <= w; d++) {
      int j = pos + d;
      if (j < 0 || j >= n) continue;
      float a = 1.0f - fabsf((float) d) / (w + 1);
      fr[j] = fmaxf(fr[j], col.r * a);
      fg[j] = fmaxf(fg[j], col.g * a);
      fb[j] = fmaxf(fb[j], col.b * a);
    }
  }
  for (int i = 0; i < n; i++) {
    fr[i] *= k;
    fg[i] *= k;
    fb[i] *= k;
    it[i] = Color((uint8_t) fr[i], (uint8_t) fg[i], (uint8_t) fb[i]);
  }
}

inline Color sunset(float q) {
  static const uint8_t S[5][3] = {{255, 200, 60}, {255, 90, 0}, {200, 20, 40}, {80, 0, 120}, {10, 0, 40}};
  if (q < 0) q = 0;
  if (q > 0.999f) q = 0.999f;
  int k = (int) (q * 4);
  float f = q * 4 - k;
  return lerp(Color(S[k][0], S[k][1], S[k][2]), Color(S[k + 1][0], S[k + 1][1], S[k + 1][2]), f);
}

// ---------------------------------------------------------------- pied (RGBW)
// ---------------------------------------------------------------- prise de main (HomeKit / Matter)
// Une commande de couleur sans nom d'effet laisse l'effet tourner. On detecte donc un vrai
// changement de couleur (la luminosite seule ne change pas la couleur) et on coupe l'effet.
struct Track {
  std::string effect;
  float c[4] = {0, 0, 0, 0};
  bool init = false;
};
static Track tr_bar, tr_pied;
static float pied_base[4] = {1, 1, 1, 0};  // couleur suivie par l'effet "Respiration" du pied

inline void grab(esphome::light::LightState *s, float *c) {
  auto v = s->remote_values;
  c[0] = v.get_red(); c[1] = v.get_green(); c[2] = v.get_blue(); c[3] = v.get_white();
}

inline bool differs(const float *a, const float *b) {
  for (int i = 0; i < 4; i++)
    if (fabsf(a[i] - b[i]) > 0.02f) return true;  // ~5/255 : tolere les arrondis HS<->RGB de HomeKit/Matter
  return false;
}

// Effets de la barre qui continuent quand la couleur change : ceux qui suivent la couleur
// (Vague...) et la palette statique, qui a ses propres couleurs (selects) et ne doit pas sauter.
inline bool bar_follows_color(const std::string &e) {
  return e == "Palette statique" || e == "Vague" || e == "Respiration" || e == "Météores" || e == "Scanner" || e == "Scintillement";
}

inline void on_bar_state(esphome::light::LightState *s) {
  std::string e = s->get_effect_name();
  float now[4];
  grab(s, now);
  bool changed = tr_bar.init && differs(now, tr_bar.c);
  bool new_effect = e != tr_bar.effect;
  tr_bar.effect = e;
  for (int i = 0; i < 4; i++) tr_bar.c[i] = now[i];
  tr_bar.init = true;
  if (new_effect || !changed || e == "None" || bar_follows_color(e)) return;
  ESP_LOGI("takeover", "barre : couleur changee pendant '%s' -> effet coupe", e.c_str());
  s->turn_on().set_effect("None").perform();
}

inline void on_pied_state(esphome::light::LightState *s) {
  std::string e = s->get_effect_name();
  float now[4];
  grab(s, now);
  bool new_effect = e != tr_pied.effect;
  // l'effet ecrit sans publier : tr_pied.c = derniere image de l'effet, donc ecart = commande utilisateur
  bool changed = tr_pied.init && !new_effect && e != "None" && differs(now, tr_pied.c);
  tr_pied.effect = e;
  if (new_effect || e == "None" || !tr_pied.init) {
    for (int i = 0; i < 4; i++) tr_pied.c[i] = now[i];
    tr_pied.init = true;
  }
  if (!changed) return;
  if (e == "Respiration") {
    for (int i = 0; i < 4; i++) pied_base[i] = tr_pied.c[i] = now[i];
    return;
  }
  ESP_LOGI("takeover", "pied : couleur changee pendant '%s' -> effet coupe", e.c_str());
  s->turn_on().set_effect("None").perform();
}

// Applique une couleur au pied sans publier ni ecrire en flash a chaque image.
inline void pied_apply(esphome::light::LightState *s, float r, float g, float b, float w) {
  auto call = s->turn_on();
  call.set_transition_length(0);
  call.set_rgbw(r, g, b, w);
  call.set_publish(false);
  call.set_save(false);
  call.perform();
  grab(s, tr_pied.c);
  tr_pied.init = true;
}

inline void pied_color(esphome::light::LightState *s, Color c, float w) {
  pied_apply(s, c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, w);
}

}  // namespace bar
