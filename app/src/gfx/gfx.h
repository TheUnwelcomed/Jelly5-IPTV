/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The UI renderer: immediate-mode 2D on the GPU (the engine's sceAgc runtime
 * and its ui_screen_2d pipeline). Everything is laid out in a 1920x1080
 * logical space and drawn at the panel's resolution (4K on most TVs), so
 * geometry and text are sharp. The pipeline's rounded-box clip gives every
 * quad anti-aliased rounded corners for free.
 *
 * Colours are 0xAARRGGBB with straight alpha (as in ui_canvas.h); the
 * renderer premultiplies.
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct ui_image;

namespace gfx {

constexpr float W = 1920.f, H = 1080.f;   /* logical canvas */

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
};

/* A GPU texture (RGBA8, premultiplied). Owned by the renderer. */
struct Texture;

/* Brings the renderer up once the display runs. */
bool init();

/* Panel pixels per logical pixel (2 on a 4K panel). */
float scale();

void begin_frame();          /* frame_begin + clear */
/* Drawing into a frame someone else began (the player's): resets the
 * renderer's state without starting a frame. */
void begin_overlay();
void end_frame();            /* present */
/* Presents the frame begin_overlay drew into and frees the textures released
 * frames ago: the player's loop never reaches end_frame. */
void end_overlay();

/* Textures. Release is deferred until the GPU is done with the frames in flight. */
Texture *texture_from_pixels(const uint32_t *rgba, int w, int h, int stride_px);
Texture *texture_from_image(const ui_image *img);
/* Jelly5-IPTV: how the GPU is told of it, for who draws by himself (ui/hall.cpp); null: plain white. */
bool texture_sharp(const Texture *t, uint32_t tsharp[8]);
void texture_release(Texture *t);
int texture_width(const Texture *t);
/* Text kept as textures (for the periodic health line). */
size_t text_cache_size();
int texture_height(const Texture *t);

/* Multiply the opacity of everything that follows (nests). */
void push_opacity(float a);
void pop_opacity();

/* Jelly5-IPTV, JELLY5_THEMES_V1: the colours everything is drawn in, so far from one theme to
 * another (gfx_tone.h). */
struct Tone;
void set_tones(const Tone &from, const Tone &to, float t);
/* What is drawn between the two keeps its own colours (a theme's own scenery); or is a jellyfish. */
void push_plain();
void pop_plain();
void push_life();
void pop_life();
/* A picture between the two is seen so much more as it is (1: quite), whatever the theme sees it through. */
void push_bright(float much);
void pop_bright();
/* What is drawn between the two is k times as large, its (0, 0) at (x, y) of what is around it. */
void push_place(float x, float y, float k);
void pop_place();

/* Clip everything that follows to r (axis-aligned scissor), or reset. */
void push_scissor(const Rect &r);
void pop_scissor();

/* A rectangle with rounded corners, a solid colour. */
void fill(const Rect &r, uint32_t color, float radius = 0);
/* A vertical gradient (top to bottom colours). */
void fill_vgradient(const Rect &r, uint32_t top, uint32_t bottom, float radius = 0);
/* A horizontal gradient (left to right colours). */
void fill_hgradient(const Rect &r, uint32_t left, uint32_t right, float radius = 0);
/* A texture into r: stretched, or cropped to fill it (cover). */
void image(const Rect &r, const Texture *t, float opacity = 1, float radius = 0, bool cover = true);
/* Frosted glass: blurs what is already drawn under r (Gaussian, sigma in logical
 * pixels) and puts it back into r's rounded shape. Draw the panel's tint over
 * it. false (nothing drawn) when the GPU has no room for it this frame. */
/* Returns 0 (nothing drawn), 1 (the blurred backdrop, as through a lens: draw a
 * tint and rim over it) or 2 (the whole liquid glass pane, by its shader). */
int backdrop_blur(const Rect &r, float radius, float sigma = 24.f, float opacity = 1.f, float lift = 0.f);
/* A fade at a scrolling list's edges: every quad drawn until pop_fade_mask is cut
 * where the ramps start and end and faded per corner, so it goes from opaque
 * inside r to clear at its edges over the given lengths (0: that edge stays
 * hard). Done in the geometry: no layer, nothing read back. */
void push_fade_mask(const Rect &r, float top, float bottom, float left = 0, float right = 0);
void pop_fade_mask();
/* Whether a fade mask is on (masks do not nest: an inner one would end the outer). */
bool fade_mask_active();
/* The frame being drawn: counts begin_frame and begin_overlay. */
uint64_t frame_index();
/* Where the glass's light comes from (screen direction, x right, y down); the
 * shell tilts it with the DualSense. Returns true when it moved enough to redraw. */
bool set_glass_light(float x, float y);
/* The lit rim of a glass pane: a thin line of light around r's rounded shape. */
void rim(const Rect &r, float radius, float opacity = 1.f);
/* Part of a texture (u, v in 0..1), e.g. one thumbnail of a sheet. */
void image_uv(const Rect &r, const Texture *t, float u0, float v0, float u1, float v1, float opacity = 1,
              float radius = 0);
/* Jelly5-IPTV: small vector art (ui/jelly.h), soft-edged at any scale; one draw each.
 * At most 96 points (gfx_vector.h). */
struct Point {
    float x = 0, y = 0;
};
/* A line through n points, `width` wide, its colour running from `from` to `to`; closed:
 * the last point joined to the first; soft: light rather than a line, strongest in its
 * middle and gone at its edges. */
void stroke(const Point *p, int n, float width, uint32_t from, uint32_t to, bool closed = false, bool soft = false);
/* The same, each point in a colour and with a width of its own. */
struct Inked {
    float x = 0, y = 0, width = 1;
    uint32_t color = 0;
};
void line(const Inked *p, int n, bool closed = false, bool soft = false);
/* The shape n points go round, all of them in sight of `centre`, filled: `top` at its
 * highest point to `bottom` at its lowest. */
void shape(const Point *p, int n, Point centre, uint32_t top, uint32_t bottom);
/* Light: the colour in the middle, nothing at rx and ry from it. */
void glow(Point centre, float rx, float ry, uint32_t color);
/* A surface: n points (at most 2048), each in a colour of its own, and the triangles between
 * them. Its outer edge is hard: a stroke along it softens it. */
struct Tinted {
    float x = 0, y = 0;
    uint32_t color = 0;
};
void surface(const Tinted *p, int n, const uint16_t *triangles, int ni);
/* A picture on any such surface: each point has its place in the texture (0..1) too, and the
 * colour the picture is seen through there. */
struct Placed {
    float x = 0, y = 0, u = 0, v = 0;
    uint32_t color = 0xffffffffu;
};
void picture(const Texture *t, const Placed *p, int n, const uint16_t *triangles, int ni);
/* Many of all these as one: made once, drawn as often as one likes, wherever it is wanted, in
 * one draw. Its colours are as given: no opacity and no theme is in them. */
class Drawing {
public:
    void clear();
    /* For who takes the mesh as it is (ui/company.cpp): so many real pixels there will be to one of its own. */
    void clear(float scale) { clear(), m_scale = scale; }
    bool empty() const { return m_i.empty(); }
    /* false: it was made for another panel's pixels; make it anew. */
    bool good() const;
    void stroke(const Point *p, int n, float width, uint32_t from, uint32_t to, bool closed = false, bool soft = false);
    void line(const Inked *p, int n, bool closed = false, bool soft = false);
    void shape(const Point *p, int n, Point centre, uint32_t top, uint32_t bottom);
    /* All that is below a line of points, from the left to the right, down to `foot`. */
    void below(const Point *p, int n, float foot, uint32_t top, uint32_t bottom);
    void glow(Point centre, float rx, float ry, uint32_t color);
    void surface(const Tinted *p, int n, const uint16_t *triangles, int ni);
    void draw(float dx = 0, float dy = 0, float opacity = 1) const;

    struct Vertex {
        float x, y;
        uint32_t rgba;                         /* premultiplied */
    };
    const std::vector<Vertex> &dots() const { return m_v; }
    const std::vector<uint16_t> &corners() const { return m_i; }

private:
    std::vector<Vertex> m_v;
    std::vector<uint16_t> m_i;
    float m_scale = 0;
    void take();
};
/* Strokes, lines, shapes, light, surfaces and small round spots go in there from now on, and not on the
 * screen; nullptr: on the screen again. */
void draw_into(Drawing *d);
/* What is drawn between the two is light: it is added to what is there, and hides nothing of it. */
void push_light();
void pop_light();
/* A soft drop shadow for a rounded box at r. */
void shadow(const Rect &r, float radius, float blur, float opacity, float dy = 0);

/* Text. Laid out and rasterised once per (text, style), then cached. */
enum Weight { Regular, Medium, SemiBold, Bold };

struct TextStyle {
    Weight weight = Medium;
    float size = 26;                   /* logical px */
    float max_w = 0;                   /* single line: ellipsis past this */
    int max_lines = 1;                 /* > 1: wrap within max_w */
    float line_h = 0;                  /* wrapped line advance (0 = 1.4 x size) */
};

/* Draws text with its first baseline at (x, baseline). Returns the width. */
float text(float x, float baseline, const std::string &s, const TextStyle &st, uint32_t color,
           int align = 0 /* 0 left, 1 centre, 2 right */);
float text_width(const std::string &s, const TextStyle &st);

/* PS VR2 (nothing on the TV): r lifted towards the viewer by depth metres,
 * as drawn when the frame ends (what is drawn over it later goes with it).
 * key: the same for the same thing from frame to frame (it eases, with a
 * bounce when new); glow: a halo of its colours behind it. */
void vr_lift(const Rect &r, float radius, float depth, float feather, unsigned key, bool glow, float opacity = 1.f,
             float below = 0.f);
/* PS VR2: a screen's background is drawn, nothing over it yet: kept as the
 * world far behind, and cleared so what comes next floats in the room.
 * True when cleared (leave out scrims and dimming meant for the TV). */
bool vr_world();
float vr_depth_now();   /* the depth vr_depth set */
/* The room's art (blurred) and where it lies on the canvas: glass in the room
 * shows it, frosted, through its panes. Cleared as each frame's room begins. */
void vr_room_art(const Texture *blurred, const Rect &where, float opacity);
/* Jelly5-IPTV, JELLY5_HALL_V1: what the panes there are smoked with, over whatever is bright behind them
 * (0: nothing, as in a room that is dark itself). */
void vr_pane(uint32_t tint);
/* A new screen in the room: its things glide forward into place (~0.4 s). */
void vr_scene_enter();
/* The far wall's layers added together (each drawn with its share of the
 * picture): cross-fading pictures that thin out at their edges, where one
 * over another would let the ones under show. */
void vr_additive(bool on);
bool vr_scene_settling();
unsigned vr_key(const std::string &s, unsigned salt = 0);
/* PS VR2 menus: how far past the canvas's edges is shown (logical px, each
 * side), so rows draw on into it; 0 on the TV. canvas(): the whole shown
 * area, for a background that fills it. */
float margin_x();
float margin_y();
Rect canvas();
/* PS VR2: a VR screen of its own. Between begin (true only in the headset)
 * and end, drawing goes into the room as objects, each at the depth set last
 * (metres towards the viewer; negative: further away). Lifts (vr_lift) bring
 * what lies inside them out to their depth; shadows stay where they fall.
 * Draw the canvas's own things (the bar, menus) after end. */
bool vr_scene_begin();
void vr_scene_end();
bool vr_scene();
void vr_depth(float metres);

/* Drops cached textures that were not drawn for a while (call once per frame). */
void collect();

} // namespace gfx
