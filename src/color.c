#include "dtheme.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_PSD
#define STBI_NO_TGA
#define STBI_NO_HDR
#define STBI_NO_PIC
#include <stb/stb_image.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ============================================================================
// 1. BASIC MATH & HEX UTILITIES
// ============================================================================

int clamp_i(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

double clamp_d(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline double sanitize_deg(double deg) {
    deg = fmod(deg, 360.0);
    if (deg < 0.0) deg += 360.0;
    return deg;
}

static inline double diff_deg(double a, double b) {
    return 180.0 - fabs(fabs(a - b) - 180.0);
}

static inline double rotation_dir(double from, double to) {
    double inc = sanitize_deg(to - from);
    return inc <= 180.0 ? 1.0 : -1.0;
}

static inline double signum_d(double x) {
    return (x > 0.0) - (x < 0.0);
}

static inline double linearized(int rgb_comp) {
    double norm = rgb_comp / 255.0;
    return norm <= 0.040449936 ? (norm / 12.92) * 100.0
                               : pow((norm + 0.055) / 1.055, 2.4) * 100.0;
}

static inline int delinearized(double lin) {
    double norm = lin / 100.0;
    double d = norm <= 0.0031308 ? norm * 12.92
                                 : 1.055 * pow(norm, 1.0 / 2.4) - 0.055;
    return clamp_i((int)round(d * 255.0), 0, 255);
}

static inline double y_from_lstar(double lstar) {
    double ke = (lstar + 16.0) / 116.0;
    double ke3 = ke * ke * ke;
    return (ke3 > 0.0088564516 ? ke3 : (lstar / 903.2962962)) * 100.0;
}

static inline double lstar_from_y(double y) {
    double yn = y / 100.0;
    return yn <= 0.0088564516 ? 903.2962962 * yn : 116.0 * cbrt(yn) - 16.0;
}

double lstar_from_argb(uint32_t argb) {
    double r = linearized((argb >> 16) & 0xFF);
    double g = linearized((argb >> 8) & 0xFF);
    double b = linearized(argb & 0xFF);
    double y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
    return lstar_from_y(y);
}

bool parse_hex_argb(const char *s, uint32_t *out) {
    if (!s || !out) return false;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '#') s++;
    if (strlen(s) < 6) return false;
    for (int i = 0; i < 6; i++) {
        if (!isxdigit((unsigned char)s[i])) return false;
    }
    unsigned int r = 0, g = 0, b = 0;
    if (sscanf(s, "%02x%02x%02x", &r, &g, &b) != 3) return false;
    *out = 0xFF000000u | (r << 16) | (g << 8) | b;
    return true;
}

void hex6_str(uint32_t argb, char out[8]) {
    snprintf(out, 8, "#%02x%02x%02x",
             (argb >> 16) & 0xFF, (argb >> 8) & 0xFF, argb & 0xFF);
}

void hex_mix(const char *hex_a, const char *hex_b, double t, char out[8]) {
    unsigned int ar = 0, ag = 0, ab = 0, br = 0, bg = 0, bb = 0;
    sscanf(hex_a + (hex_a[0] == '#' ? 1 : 0), "%02x%02x%02x", &ar, &ag, &ab);
    sscanf(hex_b + (hex_b[0] == '#' ? 1 : 0), "%02x%02x%02x", &br, &bg, &bb);
    int r = clamp_i((int)round(ar + ((int)br - (int)ar) * t), 0, 255);
    int g = clamp_i((int)round(ag + ((int)bg - (int)ag) * t), 0, 255);
    int b = clamp_i((int)round(ab + ((int)bb - (int)ab) * t), 0, 255);
    snprintf(out, 8, "#%02x%02x%02x", r, g, b);
}

void hex_darken(const char *hex_c, double t, char out[8]) {
    hex_mix(hex_c, "#000000", t, out);
}

static uint32_t argb_mix_linear(uint32_t a, uint32_t b, double t) {
    t = clamp_d(t, 0.0, 1.0);
    if (t <= 0.0005) return a;
    if (t >= 0.9995) return b;
    double ar = linearized((a >> 16) & 0xFF), ag = linearized((a >> 8) & 0xFF), ab = linearized(a & 0xFF);
    double br = linearized((b >> 16) & 0xFF), bg = linearized((b >> 8) & 0xFF), bb = linearized(b & 0xFF);
    int r = delinearized(ar + (br - ar) * t);
    int g = delinearized(ag + (bg - ag) * t);
    int bl = delinearized(ab + (bb - ab) * t);
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

static uint32_t argb_darken(uint32_t c, double t) {
    char h[8], out[8];
    hex6_str(c, h);
    hex_darken(h, t, out);
    uint32_t res = c;
    parse_hex_argb(out, &res);
    return res;
}

// ============================================================================
// 2. PERCEPTUAL CAM16 + HCT COLOR ENGINE
// ============================================================================

#define VC_N      0.18418651851244416
#define VC_AW     29.980997194447333
#define VC_NBB    1.0169191804458755
#define VC_NCB    1.0169191804458755
#define VC_C      0.69
#define VC_NC     1.0
#define VC_FL     0.3884814537800353
#define VC_Z      1.909169568483652
#define VC_RGB_D0 1.02117770275752
#define VC_RGB_D1 0.9863077294280124
#define VC_RGB_D2 0.9339605082802299

Cam16 cam16_from_argb(uint32_t argb) {
    double r = linearized((argb >> 16) & 0xFF);
    double g = linearized((argb >> 8) & 0xFF);
    double b = linearized(argb & 0xFF);

    double x = 0.41233895 * r + 0.35762064 * g + 0.18051042 * b;
    double y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
    double z = 0.01932141 * r + 0.11916382 * g + 0.95034478 * b;

    double r_c = ( 0.401288 * x + 0.650173 * y - 0.051461 * z) * VC_RGB_D0;
    double g_c = (-0.250268 * x + 1.204414 * y + 0.045854 * z) * VC_RGB_D1;
    double b_c = (-0.002079 * x + 0.048952 * y + 0.953127 * z) * VC_RGB_D2;

    double r_af = pow(VC_FL * fabs(r_c) / 100.0, 0.42);
    double g_af = pow(VC_FL * fabs(g_c) / 100.0, 0.42);
    double b_af = pow(VC_FL * fabs(b_c) / 100.0, 0.42);

    double r_a = signum_d(r_c) * 400.0 * r_af / (r_af + 27.13);
    double g_a = signum_d(g_c) * 400.0 * g_af / (g_af + 27.13);
    double b_a = signum_d(b_c) * 400.0 * b_af / (b_af + 27.13);

    double a  = (11.0 * r_a - 12.0 * g_a + b_a) / 11.0;
    double bb = (r_a + g_a - 2.0 * b_a) / 9.0;
    double u  = (20.0 * r_a + 20.0 * g_a + 21.0 * b_a) / 20.0;
    double p2 = (40.0 * r_a + 20.0 * g_a + b_a) / 20.0;

    double rad = atan2(bb, a);
    double hue = sanitize_deg(rad * 180.0 / M_PI);

    double ac = p2 * VC_NBB;
    double j = 100.0 * pow(fmax(0.0, ac / VC_AW), VC_C * VC_Z);

    double h_prime = (hue < 20.14) ? hue + 360.0 : hue;
    double et = 0.25 * (cos(h_prime * M_PI / 180.0 + 2.0) + 3.8);
    double p1 = 50000.0 / 13.0 * et * VC_NC * VC_NCB;
    double t = p1 * hypot(a, bb) / (u + 0.305);
    double alpha = pow(1.64 - pow(0.29, VC_N), 0.73) * pow(fmax(0.0, t), 0.9);
    double c = alpha * sqrt(fmax(0.0, j / 100.0));

    return (Cam16){ hue, c, j };
}

static const double Y_TO_LINRGB[3][3] = {
    {  3.2413774792388685, -1.5376652402851851, -0.49885366846268053 },
    { -0.9691452513005321,  1.8758853451067872,  0.04156585616912061 },
    {  0.05562093689691305,-0.20395524564742123, 1.0571799111220335  }
};

static uint32_t cam16_xyz_from_jch(double j, double c, double h,
                                   double *out_x, double *out_y, double *out_z) {
    if (c <= 0.0 || j <= 0.0) {
        *out_x = *out_y = *out_z = 0.0;
        return 0;
    }

    double alpha = c / sqrt(j / 100.0);
    double t = pow(alpha / pow(1.64 - pow(0.29, VC_N), 0.73), 1.0 / 0.9);
    double h_rad = h * M_PI / 180.0;
    double et = 0.25 * (cos(h_rad + 2.0) + 3.8);
    double ac = VC_AW * pow(j / 100.0, 1.0 / (VC_C * VC_Z));
    double p1 = 50000.0 / 13.0 * et * VC_NC * VC_NCB;
    double p2 = ac / VC_NBB;

    double h_sin = sin(h_rad);
    double h_cos = cos(h_rad);

    double gamma = 23.0 * (p2 + 0.305) * t / (23.0 * p1 + 11.0 * t * h_cos + 108.0 * t * h_sin);
    double a = gamma * h_cos;
    double b = gamma * h_sin;

    double r_a = (460.0 * p2 + 451.0 * a + 288.0 * b) / 1403.0;
    double g_a = (460.0 * p2 - 891.0 * a - 261.0 * b) / 1403.0;
    double b_a = (460.0 * p2 - 220.0 * a - 6300.0 * b) / 1403.0;

    double r_c = signum_d(r_a) * (100.0 / VC_FL) * pow(fmax(0.0, 27.13 * fabs(r_a) / (400.0 - fabs(r_a))), 1.0 / 0.42);
    double g_c = signum_d(g_a) * (100.0 / VC_FL) * pow(fmax(0.0, 27.13 * fabs(g_a) / (400.0 - fabs(g_a))), 1.0 / 0.42);
    double b_c = signum_d(b_a) * (100.0 / VC_FL) * pow(fmax(0.0, 27.13 * fabs(b_a) / (400.0 - fabs(b_a))), 1.0 / 0.42);

    double r_f = r_c / VC_RGB_D0;
    double g_f = g_c / VC_RGB_D1;
    double b_f = b_c / VC_RGB_D2;

    *out_x =  1.86206786 * r_f - 1.01125463 * g_f + 0.14918677 * b_f;
    *out_y =  0.38752654 * r_f + 0.62144744 * g_f - 0.00897398 * b_f;
    *out_z = -0.01584150 * r_f - 0.03412294 * g_f + 1.04996444 * b_f;
    return 1;
}

static uint32_t argb_from_xyz(double x, double y, double z) {
    double rL = Y_TO_LINRGB[0][0] * x + Y_TO_LINRGB[0][1] * y + Y_TO_LINRGB[0][2] * z;
    double gL = Y_TO_LINRGB[1][0] * x + Y_TO_LINRGB[1][1] * y + Y_TO_LINRGB[1][2] * z;
    double bL = Y_TO_LINRGB[2][0] * x + Y_TO_LINRGB[2][1] * y + Y_TO_LINRGB[2][2] * z;
    int r = delinearized(rL);
    int g = delinearized(gL);
    int b = delinearized(bL);
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

uint32_t hct_solve_to_argb(double hue, double chroma, double lstar) {
    if (chroma < 0.0001 || lstar < 0.0001 || lstar > 99.9999) {
        double y = y_from_lstar(lstar);
        int c = delinearized(y);
        return 0xFF000000u | ((uint32_t)c << 16) | ((uint32_t)c << 8) | (uint32_t)c;
    }

    hue = sanitize_deg(hue);
    double y_target = y_from_lstar(lstar);

    double j_lo = 0.0, j_hi = 100.0;
    uint32_t best_argb = 0xFF000000u;
    double best_d = 1e9;

    double c_lo = 0.0, c_hi = chroma;
    for (int ci = 0; ci < 12; ci++) {
        double c_mid = (ci == 0) ? chroma : 0.5 * (c_lo + c_hi);
        j_lo = 0.0; j_hi = 100.0;
        double x = 0, y = 0, z = 0;
        for (int ji = 0; ji < 14; ji++) {
            double j_mid = 0.5 * (j_lo + j_hi);
            cam16_xyz_from_jch(j_mid, c_mid, hue, &x, &y, &z);
            if (y < y_target) j_lo = j_mid;
            else j_hi = j_mid;
        }

        double rL = Y_TO_LINRGB[0][0] * x + Y_TO_LINRGB[0][1] * y + Y_TO_LINRGB[0][2] * z;
        double gL = Y_TO_LINRGB[1][0] * x + Y_TO_LINRGB[1][1] * y + Y_TO_LINRGB[1][2] * z;
        double bL = Y_TO_LINRGB[2][0] * x + Y_TO_LINRGB[2][1] * y + Y_TO_LINRGB[2][2] * z;

        bool in_gamut = (rL >= -0.05 && rL <= 100.05 &&
                         gL >= -0.05 && gL <= 100.05 &&
                         bL >= -0.05 && bL <= 100.05);

        if (in_gamut) {
            best_argb = argb_from_xyz(x, y, z);
            if (ci == 0) return best_argb;
            c_lo = c_mid;
        } else {
            c_hi = c_mid;
            uint32_t cand = argb_from_xyz(x, y, z);
            double d = fabs(lstar_from_argb(cand) - lstar);
            if (d < best_d) { best_d = d; best_argb = cand; }
        }
    }
    return best_argb;
}

static uint32_t blend_harmonize_scaled(uint32_t design_color, uint32_t source_color, double max_rot_deg) {
    if (max_rot_deg <= 0.05) return design_color;
    Cam16 from_cam = cam16_from_argb(design_color);
    Cam16 to_cam = cam16_from_argb(source_color);
    double from_l = lstar_from_argb(design_color);
    double diff = diff_deg(from_cam.hue, to_cam.hue);
    double rot = fmin(diff * 0.40, max_rot_deg);
    double out_hue = sanitize_deg(from_cam.hue + rot * rotation_dir(from_cam.hue, to_cam.hue));
    return hct_solve_to_argb(out_hue, from_cam.chroma, from_l);
}

// Perceptual blend between a wallpaper-derived chromatic color (strength=0.0)
// and an inspiration preset color (strength=1.0).
static uint32_t blend_chromatic_inspiration(uint32_t wallpaper_argb, uint32_t preset_argb, double strength) {
    strength = clamp_d(strength, 0.0, 1.0);
    if (strength <= 0.001) return wallpaper_argb;
    if (strength >= 0.999) return preset_argb;

    Cam16 w_cam = cam16_from_argb(wallpaper_argb);
    Cam16 p_cam = cam16_from_argb(preset_argb);
    if (w_cam.chroma < 5.0 || p_cam.chroma < 5.0) {
        return argb_mix_linear(wallpaper_argb, preset_argb, strength);
    }

    double w_l = lstar_from_argb(wallpaper_argb);
    double p_l = lstar_from_argb(preset_argb);

    double d_h = diff_deg(w_cam.hue, p_cam.hue) * rotation_dir(w_cam.hue, p_cam.hue);
    double out_h = sanitize_deg(w_cam.hue + d_h * strength);
    double out_c = w_cam.chroma + (p_cam.chroma - w_cam.chroma) * strength;
    double out_l = w_l + (p_l - w_l) * strength;
    return hct_solve_to_argb(out_h, out_c, out_l);
}

// Find the sRGB cusp lightness for a hue so accents stay deep and rich
// rather than washing out into chalky pastels.
static double adaptive_cusp_lstar(double hue) {
    hue = sanitize_deg(hue);
    double best_l = 52.0;
    double best_sat = -1.0;
    for (int l = 38; l <= 76; l += 2) {
        uint32_t argb = hct_solve_to_argb(hue, 80.0, (double)l);
        int r = (argb >> 16) & 0xFF;
        int g = (argb >> 8) & 0xFF;
        int b = argb & 0xFF;
        int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
        int mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
        if (mx < 140) continue;
        double sat = (double)(mx - mn) - 0.65 * (double)mn;
        if (sat > best_sat) {
            best_sat = sat;
            best_l = (double)l;
        }
    }
    return best_l;
}

static uint32_t adaptive_accent_solve(double hue, double chroma, double src_lstar, bool dark) {
    double cusp = adaptive_cusp_lstar(hue);
    double clamped_src = clamp_d(src_lstar, 40.0, 68.0);
    double target_l = dark
        ? clamp_d(0.72 * cusp + 0.28 * clamped_src, 44.0, 72.0)
        : clamp_d(0.75 * cusp + 0.25 * clamped_src - 6.0, 36.0, 54.0);
    return hct_solve_to_argb(hue, chroma, target_l);
}

static const char *contrast_on_color(uint32_t argb) {
    return (lstar_from_argb(argb) >= 62.0) ? "#050505" : "#fafafa";
}

// ============================================================================
// 3. BUILT-IN INSPIRATION PRESETS
// ============================================================================

static const InspirationPreset g_builtin_presets[] = {
    // 1. Vercel Black (default)
    {
        .name = "vercel-black",
        .description = "Pure pitch-black Vercel Geist surfaces with crisp high-contrast accents",
        .is_builtin = true,
        .dark = {
            .background = 0xFF050505u, .foreground = 0xFFEDEDEDu,
            .surface = 0xFF0A0A0Au, .on_surface = 0xFFFAFAFAu,
            .surface_variant = 0xFF141414u, .on_surface_variant = 0xFFA1A1AAu,
            .outline = 0xFF52525Bu, .outline_variant = 0xFF262626u,
            .inverse_surface = 0xFFFAFAFAu, .inverse_on_surface = 0xFF09090Bu,
            .primary = 0xFF0070F3u, .secondary = 0xFF7928CAu, .tertiary = 0xFF2DD4BFu,
            .error = 0xFFFF4D4Fu, .warning = 0xFFF5A623u, .success = 0xFF22C55Eu,
            .ansi = {
                0xFF0A0A0Au, 0xFF6E0E0Au, 0xFF0F6657u, 0xFFDCA842u,
                0xFF37667Eu, 0xFF6C2266u, 0xFF1A8C77u, 0xFFA1A1AAu,
                0xFF262626u, 0xFFBE2B21u, 0xFF22C55Eu, 0xFFF5A623u,
                0xFF528CA9u, 0xFF933087u, 0xFF2DD4BFu, 0xFFF5F7FAu
            }
        },
        .light = {
            .background = 0xFFFAFAFAu, .foreground = 0xFF09090Bu,
            .surface = 0xFFFFFFFFu, .on_surface = 0xFF09090Bu,
            .surface_variant = 0xFFF4F4F5u, .on_surface_variant = 0xFF52525Bu,
            .outline = 0xFF71717Au, .outline_variant = 0xFFE4E4E7u,
            .inverse_surface = 0xFF18181Bu, .inverse_on_surface = 0xFFFAFAFAu,
            .primary = 0xFF0070F3u, .secondary = 0xFF7928CAu, .tertiary = 0xFF0D9488u,
            .error = 0xFFDC2626u, .warning = 0xFFD97706u, .success = 0xFF16A34Au,
            .ansi = {
                0xFFF4F4F5u, 0xFFDC2626u, 0xFF16A34Au, 0xFFD97706u,
                0xFF0070F3u, 0xFF7928CAu, 0xFF0D9488u, 0xFF52525Bu,
                0xFF71717Au, 0xFFEF4444u, 0xFF22C55Eu, 0xFFF59E0Bu,
                0xFF2563EBu, 0xFF9333EAu, 0xFF0F766Eu, 0xFF09090Bu
            }
        }
    },
    // 2. Nord
    {
        .name = "nord",
        .description = "Arctic north-bluish Polar Night, Snow Storm, Frost & Aurora palette",
        .is_builtin = true,
        .dark = {
            .background = 0xFF2E3440u, .foreground = 0xFFECEFF4u,
            .surface = 0xFF3B4252u, .on_surface = 0xFFECEFF4u,
            .surface_variant = 0xFF434C5Eu, .on_surface_variant = 0xFFD8DEE9u,
            .outline = 0xFF4C566Au, .outline_variant = 0xFF434C5Eu,
            .inverse_surface = 0xFFECEFF4u, .inverse_on_surface = 0xFF2E3440u,
            .primary = 0xFF88C0D0u, .secondary = 0xFF81A1C1u, .tertiary = 0xFF8FBCBBu,
            .error = 0xFFBF616Au, .warning = 0xFFEBCB8Bu, .success = 0xFFA3BE8Cu,
            .ansi = {
                0xFF3B4252u, 0xFFBF616Au, 0xFFA3BE8Cu, 0xFFEBCB8Bu,
                0xFF81A1C1u, 0xFFB48EADu, 0xFF88C0D0u, 0xFFE5E9F0u,
                0xFF4C566Au, 0xFFBF616Au, 0xFFA3BE8Cu, 0xFFEBCB8Bu,
                0xFF81A1C1u, 0xFFB48EADu, 0xFF8FBCBBu, 0xFFECEFF4u
            }
        },
        .light = {
            .background = 0xFFECEFF4u, .foreground = 0xFF2E3440u,
            .surface = 0xFFE5E9F0u, .on_surface = 0xFF2E3440u,
            .surface_variant = 0xFFD8DEE9u, .on_surface_variant = 0xFF4C566Au,
            .outline = 0xFF4C566Au, .outline_variant = 0xFFD8DEE9u,
            .inverse_surface = 0xFF2E3440u, .inverse_on_surface = 0xFFECEFF4u,
            .primary = 0xFF5E81ACu, .secondary = 0xFF81A1C1u, .tertiary = 0xFF88C0D0u,
            .error = 0xFFBF616Au, .warning = 0xFFD08770u, .success = 0xFF83A06Cu,
            .ansi = {
                0xFFD8DEE9u, 0xFFBF616Au, 0xFF83A06Cu, 0xFFD08770u,
                0xFF5E81ACu, 0xFFB48EADu, 0xFF689DADu, 0xFF4C566Au,
                0xFF67758Fu, 0xFFBF616Au, 0xFFA3BE8Cu, 0xFFEBCB8Bu,
                0xFF81A1C1u, 0xFFB48EADu, 0xFF88C0D0u, 0xFF2E3440u
            }
        }
    },
    // 3. Catppuccin (Mocha / Latte)
    {
        .name = "catppuccin",
        .description = "Soothing pastel Catppuccin Mocha (dark) and Latte (light)",
        .is_builtin = true,
        .dark = {
            .background = 0xFF1E1E2Eu, .foreground = 0xFFCDD6F4u,
            .surface = 0xFF181825u, .on_surface = 0xFFCDD6F4u,
            .surface_variant = 0xFF313244u, .on_surface_variant = 0xFFBAC2DEu,
            .outline = 0xFF585B70u, .outline_variant = 0xFF45475Au,
            .inverse_surface = 0xFFCDD6F4u, .inverse_on_surface = 0xFF1E1E2Eu,
            .primary = 0xFF89B4FAu, .secondary = 0xFFCBA6F7u, .tertiary = 0xFF94E2D5u,
            .error = 0xFFF38BA8u, .warning = 0xFFF9E2AFu, .success = 0xFFA6E3A1u,
            .ansi = {
                0xFF45475Au, 0xFFF38BA8u, 0xFFA6E3A1u, 0xFFF9E2AFu,
                0xFF89B4FAu, 0xFFF5C2E7u, 0xFF94E2D5u, 0xFFBAC2DEu,
                0xFF585B70u, 0xFFF38BA8u, 0xFFA6E3A1u, 0xFFF9E2AFu,
                0xFF89B4FAu, 0xFFCBA6F7u, 0xFF94E2D5u, 0xFFA6ADC8u
            }
        },
        .light = {
            .background = 0xFFEFF1F5u, .foreground = 0xFF4C4F69u,
            .surface = 0xFFE6E9EFu, .on_surface = 0xFF4C4F69u,
            .surface_variant = 0xFFCCD0DAu, .on_surface_variant = 0xFF6C6F85u,
            .outline = 0xFF9CA0B0u, .outline_variant = 0xFFBCC0CCu,
            .inverse_surface = 0xFF4C4F69u, .inverse_on_surface = 0xFFEFF1F5u,
            .primary = 0xFF1E66F5u, .secondary = 0xFF8839EFu, .tertiary = 0xFF179299u,
            .error = 0xFFD20F39u, .warning = 0xFFDF8E1Du, .success = 0xFF40A02Bu,
            .ansi = {
                0xFFCCD0DAu, 0xFFD20F39u, 0xFF40A02Bu, 0xFFDF8E1Du,
                0xFF1E66F5u, 0xFFEA76CBu, 0xFF179299u, 0xFF5C5F77u,
                0xFF6C6F85u, 0xFFD20F39u, 0xFF40A02Bu, 0xFFDF8E1Du,
                0xFF1E66F5u, 0xFF8839EFu, 0xFF179299u, 0xFF4C4F69u
            }
        }
    },
    // 4. Tokyo Night
    {
        .name = "tokyo-night",
        .description = "Deep indigo neon Tokyo Night (dark) and Tokyo Day (light)",
        .is_builtin = true,
        .dark = {
            .background = 0xFF1A1B26u, .foreground = 0xFFC0CAF5u,
            .surface = 0xFF24283Bu, .on_surface = 0xFFC0CAF5u,
            .surface_variant = 0xFF2F3549u, .on_surface_variant = 0xFFA9B1D6u,
            .outline = 0xFF565F89u, .outline_variant = 0xFF3B4261u,
            .inverse_surface = 0xFFC0CAF5u, .inverse_on_surface = 0xFF1A1B26u,
            .primary = 0xFF7AA2F7u, .secondary = 0xFFBB9AF7u, .tertiary = 0xFF7DCFFFu,
            .error = 0xFFF7768Eu, .warning = 0xFFE0AF68u, .success = 0xFF9ECE6Au,
            .ansi = {
                0xFF15161Eu, 0xFFF7768Eu, 0xFF9ECE6Au, 0xFFE0AF68u,
                0xFF7AA2F7u, 0xFFBB9AF7u, 0xFF7DCFFFu, 0xFFA9B1D6u,
                0xFF414868u, 0xFFF7768Eu, 0xFF9ECE6Au, 0xFFE0AF68u,
                0xFF7AA2F7u, 0xFFBB9AF7u, 0xFF7DCFFFu, 0xFFC0CAF5u
            }
        },
        .light = {
            .background = 0xFFE1E2E7u, .foreground = 0xFF3760BFu,
            .surface = 0xFFD5D6DBu, .on_surface = 0xFF343B58u,
            .surface_variant = 0xFFC4C8DAu, .on_surface_variant = 0xFF6172B0u,
            .outline = 0xFF848CB5u, .outline_variant = 0xFFA8AECBu,
            .inverse_surface = 0xFF343B58u, .inverse_on_surface = 0xFFE1E2E7u,
            .primary = 0xFF2E7DE9u, .secondary = 0xFF9854F1u, .tertiary = 0xFF007197u,
            .error = 0xFFF52A65u, .warning = 0xFF8C6C3Eu, .success = 0xFF587539u,
            .ansi = {
                0xFFC4C8DAu, 0xFFF52A65u, 0xFF587539u, 0xFF8C6C3Eu,
                0xFF2E7DE9u, 0xFF9854F1u, 0xFF007197u, 0xFF6172B0u,
                0xFF848CB5u, 0xFFF52A65u, 0xFF587539u, 0xFF8C6C3Eu,
                0xFF2E7DE9u, 0xFF9854F1u, 0xFF007197u, 0xFF343B58u
            }
        }
    },
    // 5. Gruvbox
    {
        .name = "gruvbox",
        .description = "Warm retro groove Gruvbox Dark & Light",
        .is_builtin = true,
        .dark = {
            .background = 0xFF282828u, .foreground = 0xFFEBDBB2u,
            .surface = 0xFF32302Fu, .on_surface = 0xFFEBDBB2u,
            .surface_variant = 0xFF3C3836u, .on_surface_variant = 0xFFBDAE93u,
            .outline = 0xFF665C54u, .outline_variant = 0xFF504945u,
            .inverse_surface = 0xFFEBDBB2u, .inverse_on_surface = 0xFF282828u,
            .primary = 0xFFD79921u, .secondary = 0xFF83A598u, .tertiary = 0xFFD3869Bu,
            .error = 0xFFFB4934u, .warning = 0xFFFABD2Fu, .success = 0xFFB8BB26u,
            .ansi = {
                0xFF282828u, 0xFFCC241Du, 0xFF98971Au, 0xFFD79921u,
                0xFF458588u, 0xFFB16286u, 0xFF689D6Au, 0xFFA89984u,
                0xFF928374u, 0xFFFB4934u, 0xFFB8BB26u, 0xFFFABD2Fu,
                0xFF83A598u, 0xFFD3869Bu, 0xFF8EC07Cu, 0xFFEBDBB2u
            }
        },
        .light = {
            .background = 0xFFFBF1C7u, .foreground = 0xFF3C3836u,
            .surface = 0xFFF2E5BCu, .on_surface = 0xFF3C3836u,
            .surface_variant = 0xFFEBDBB2u, .on_surface_variant = 0xFF665C54u,
            .outline = 0xFF928374u, .outline_variant = 0xFFD5C4A1u,
            .inverse_surface = 0xFF3C3836u, .inverse_on_surface = 0xFFFBF1C7u,
            .primary = 0xFFB57614u, .secondary = 0xFF076678u, .tertiary = 0xFF8F3F71u,
            .error = 0xFF9D0006u, .warning = 0xFFB57614u, .success = 0xFF79740Eu,
            .ansi = {
                0xFFEBDBB2u, 0xFFCC241Du, 0xFF98971Au, 0xFFD79921u,
                0xFF458588u, 0xFFB16286u, 0xFF689D6Au, 0xFF7C6F64u,
                0xFF928374u, 0xFF9D0006u, 0xFF79740Eu, 0xFFB57614u,
                0xFF076678u, 0xFF8F3F71u, 0xFF427B58u, 0xFF3C3836u
            }
        }
    },
    // 6. Rose Pine
    {
        .name = "rose-pine",
        .description = "All natural pine, faux fur and Soho vibes (Main / Dawn)",
        .is_builtin = true,
        .dark = {
            .background = 0xFF191724u, .foreground = 0xFFE0DEF4u,
            .surface = 0xFF1F1D2Eu, .on_surface = 0xFFE0DEF4u,
            .surface_variant = 0xFF26233Au, .on_surface_variant = 0xFF908CAAu,
            .outline = 0xFF6E6A86u, .outline_variant = 0xFF403D52u,
            .inverse_surface = 0xFFE0DEF4u, .inverse_on_surface = 0xFF191724u,
            .primary = 0xFFC4A7E7u, .secondary = 0xFFEBBCBAu, .tertiary = 0xFF9CCFD8u,
            .error = 0xFFEB6F92u, .warning = 0xFFF6C177u, .success = 0xFF31748Fu,
            .ansi = {
                0xFF26233Au, 0xFFEB6F92u, 0xFF31748Fu, 0xFFF6C177u,
                0xFF9CCFD8u, 0xFFC4A7E7u, 0xFFEBBCBAu, 0xFFE0DEF4u,
                0xFF6E6A86u, 0xFFEB6F92u, 0xFF31748Fu, 0xFFF6C177u,
                0xFF9CCFD8u, 0xFFC4A7E7u, 0xFFEBBCBAu, 0xFFE0DEF4u
            }
        },
        .light = {
            .background = 0xFFFAF4EDu, .foreground = 0xFF575279u,
            .surface = 0xFFFFFAF3u, .on_surface = 0xFF575279u,
            .surface_variant = 0xFFF2E9E1u, .on_surface_variant = 0xFF797593u,
            .outline = 0xFF9893A5u, .outline_variant = 0xFFDFDAD9u,
            .inverse_surface = 0xFF575279u, .inverse_on_surface = 0xFFFAF4EDu,
            .primary = 0xFF907AA9u, .secondary = 0xFFD7827Eu, .tertiary = 0xFF56949Fu,
            .error = 0xFFB4637Au, .warning = 0xFFEA9D34u, .success = 0xFF286983u,
            .ansi = {
                0xFFF2E9E1u, 0xFFB4637Au, 0xFF286983u, 0xFFEA9D34u,
                0xFF56949Fu, 0xFF907AA9u, 0xFFD7827Eu, 0xFF797593u,
                0xFF9893A5u, 0xFFB4637Au, 0xFF286983u, 0xFFEA9D34u,
                0xFF56949Fu, 0xFF907AA9u, 0xFFD7827Eu, 0xFF575279u
            }
        }
    },
    // 7. Dracula
    {
        .name = "dracula",
        .description = "Classic high-contrast Dracula dark and Alucard light palette",
        .is_builtin = true,
        .dark = {
            .background = 0xFF282A36u, .foreground = 0xFFF8F8F2u,
            .surface = 0xFF21222Cu, .on_surface = 0xFFF8F8F2u,
            .surface_variant = 0xFF44475Au, .on_surface_variant = 0xFF6272A4u,
            .outline = 0xFF6272A4u, .outline_variant = 0xFF44475Au,
            .inverse_surface = 0xFFF8F8F2u, .inverse_on_surface = 0xFF282A36u,
            .primary = 0xFFBD93F9u, .secondary = 0xFFFF79C6u, .tertiary = 0xFF8BE9FDu,
            .error = 0xFFFF5555u, .warning = 0xFFFFB86Cu, .success = 0xFF50FA7Bu,
            .ansi = {
                0xFF21222Cu, 0xFFFF5555u, 0xFF50FA7Bu, 0xFFF1FA8Cu,
                0xFFBD93F9u, 0xFFFF79C6u, 0xFF8BE9FDu, 0xFFF8F8F2u,
                0xFF6272A4u, 0xFFFF6E6Eu, 0xFF69FF94u, 0xFFFFFFA5u,
                0xFFD6ACFFu, 0xFFFF92DFu, 0xFFA4FFFFu, 0xFFFFFFFFu
            }
        },
        .light = {
            .background = 0xFFFFFBEBu, .foreground = 0xFF1F1F1Fu,
            .surface = 0xFFF7F2E1u, .on_surface = 0xFF1F1F1Fu,
            .surface_variant = 0xFFEBE4D0u, .on_surface_variant = 0xFF6C664Bu,
            .outline = 0xFF999277u, .outline_variant = 0xFFD9D1BCu,
            .inverse_surface = 0xFF282A36u, .inverse_on_surface = 0xFFF8F8F2u,
            .primary = 0xFF644AC9u, .secondary = 0xFFA3144Du, .tertiary = 0xFF036A96u,
            .error = 0xFFCB3A2Au, .warning = 0xFFA34D14u, .success = 0xFF14710Au,
            .ansi = {
                0xFFEBE4D0u, 0xFFCB3A2Au, 0xFF14710Au, 0xFF846E15u,
                0xFF644AC9u, 0xFFA3144Du, 0xFF036A96u, 0xFF6C664Bu,
                0xFF999277u, 0xFFD74C3Du, 0xFF198D0Cu, 0xFF9E841Au,
                0xFF785CE0u, 0xFFBF185Au, 0xFF047FB4u, 0xFF1F1F1Fu
            }
        }
    },
    // 8. Kanagawa
    {
        .name = "kanagawa",
        .description = "Hokusai Great Wave inspired Kanagawa Wave (dark) and Lotus (light)",
        .is_builtin = true,
        .dark = {
            .background = 0xFF1F1F28u, .foreground = 0xFFDCD7BAu,
            .surface = 0xFF2A2A37u, .on_surface = 0xFFDCD7BAu,
            .surface_variant = 0xFF363646u, .on_surface_variant = 0xFFC8C093u,
            .outline = 0xFF727169u, .outline_variant = 0xFF54546Du,
            .inverse_surface = 0xFFDCD7BAu, .inverse_on_surface = 0xFF1F1F28u,
            .primary = 0xFF7E9CD8u, .secondary = 0xFF957FB8u, .tertiary = 0xFF6A9589u,
            .error = 0xFFE82424u, .warning = 0xFFDCA561u, .success = 0xFF76946Au,
            .ansi = {
                0xFF16161Du, 0xFFC34043u, 0xFF76946Au, 0xFFC0A36Eu,
                0xFF7E9CD8u, 0xFF957FB8u, 0xFF6A9589u, 0xFFC8C093u,
                0xFF727169u, 0xFFE82424u, 0xFF98BB6Cu, 0xFFE6C384u,
                0xFF7FB4CAu, 0xFF938AA9u, 0xFF7AA89Fu, 0xFFDCD7BAu
            }
        },
        .light = {
            .background = 0xFFF2ECBCu, .foreground = 0xFF545464u,
            .surface = 0xFFE7DBA0u, .on_surface = 0xFF545464u,
            .surface_variant = 0xFFD5CEA3u, .on_surface_variant = 0xFF716E61u,
            .outline = 0xFF8A8980u, .outline_variant = 0xFFC9CBD1u,
            .inverse_surface = 0xFF1F1F28u, .inverse_on_surface = 0xFFDCD7BAu,
            .primary = 0xFF4D699Bu, .secondary = 0xFFB35B79u, .tertiary = 0xFF597B75u,
            .error = 0xFFC84053u, .warning = 0xFFE98A00u, .success = 0xFF6F894Eu,
            .ansi = {
                0xFFD5CEA3u, 0xFFC84053u, 0xFF6F894Eu, 0xFF77713Fu,
                0xFF4D699Bu, 0xFFB35B79u, 0xFF597B75u, 0xFF545464u,
                0xFF8A8980u, 0xFFD7474Bu, 0xFF6E915Fu, 0xFF836F4Au,
                0xFF6693BFu, 0xFF624C83u, 0xFF5E857Au, 0xFF43436Cu
            }
        }
    },
    // 9. Everforest
    {
        .name = "everforest",
        .description = "Comfortable forest-green medium contrast Everforest Dark & Light",
        .is_builtin = true,
        .dark = {
            .background = 0xFF2D353Bu, .foreground = 0xFFD3C6AAu,
            .surface = 0xFF343F44u, .on_surface = 0xFFD3C6AAu,
            .surface_variant = 0xFF3D484Du, .on_surface_variant = 0xFF9DA9A0u,
            .outline = 0xFF7A8478u, .outline_variant = 0xFF475258u,
            .inverse_surface = 0xFFD3C6AAu, .inverse_on_surface = 0xFF2D353Bu,
            .primary = 0xFFA7C080u, .secondary = 0xFF7FBBB3u, .tertiary = 0xFFD699B6u,
            .error = 0xFFE67E80u, .warning = 0xFFDBBC7Fu, .success = 0xFF83C092u,
            .ansi = {
                0xFF343F44u, 0xFFE67E80u, 0xFFA7C080u, 0xFFDBBC7Fu,
                0xFF7FBBB3u, 0xFFD699B6u, 0xFF83C092u, 0xFFD3C6AAu,
                0xFF7A8478u, 0xFFE67E80u, 0xFFA7C080u, 0xFFDBBC7Fu,
                0xFF7FBBB3u, 0xFFD699B6u, 0xFF83C092u, 0xFFECE1C8u
            }
        },
        .light = {
            .background = 0xFFFDF6E3u, .foreground = 0xFF5C6A72u,
            .surface = 0xFFF4F0D9u, .on_surface = 0xFF5C6A72u,
            .surface_variant = 0xFFEFEBD4u, .on_surface_variant = 0xFF829181u,
            .outline = 0xFF939F91u, .outline_variant = 0xFFE0DCC7u,
            .inverse_surface = 0xFF2D353Bu, .inverse_on_surface = 0xFFD3C6AAu,
            .primary = 0xFF8DA101u, .secondary = 0xFF3A94C5u, .tertiary = 0xFFDF69BAu,
            .error = 0xFFF85552u, .warning = 0xFFDFA000u, .success = 0xFF35A77Cu,
            .ansi = {
                0xFFEFEBD4u, 0xFFF85552u, 0xFF8DA101u, 0xFFDFA000u,
                0xFF3A94C5u, 0xFFDF69BAu, 0xFF35A77Cu, 0xFF5C6A72u,
                0xFF939F91u, 0xFFF85552u, 0xFF8DA101u, 0xFFDFA000u,
                0xFF3A94C5u, 0xFFDF69BAu, 0xFF35A77Cu, 0xFF3D484Du
            }
        }
    },
    // 10. One Dark
    {
        .name = "one-dark",
        .description = "Atom One Dark & One Light balanced developer palette",
        .is_builtin = true,
        .dark = {
            .background = 0xFF282C34u, .foreground = 0xFFABB2BFu,
            .surface = 0xFF21252Bu, .on_surface = 0xFFD7DAE0u,
            .surface_variant = 0xFF2C313Cu, .on_surface_variant = 0xFF848B98u,
            .outline = 0xFF5C6370u, .outline_variant = 0xFF3E4451u,
            .inverse_surface = 0xFFD7DAE0u, .inverse_on_surface = 0xFF282C34u,
            .primary = 0xFF61AFEFu, .secondary = 0xFFC678DDu, .tertiary = 0xFF56B6C2u,
            .error = 0xFFE06C75u, .warning = 0xFFE5C07Bu, .success = 0xFF98C379u,
            .ansi = {
                0xFF21252Bu, 0xFFE06C75u, 0xFF98C379u, 0xFFE5C07Bu,
                0xFF61AFEFu, 0xFFC678DDu, 0xFF56B6C2u, 0xFFABB2BFu,
                0xFF5C6370u, 0xFFE06C75u, 0xFF98C379u, 0xFFE5C07Bu,
                0xFF61AFEFu, 0xFFC678DDu, 0xFF56B6C2u, 0xFFD7DAE0u
            }
        },
        .light = {
            .background = 0xFFFAFAFAu, .foreground = 0xFF383A42u,
            .surface = 0xFFF0F0F1u, .on_surface = 0xFF383A42u,
            .surface_variant = 0xFFE5E5E6u, .on_surface_variant = 0xFF696C77u,
            .outline = 0xFFA0A1A7u, .outline_variant = 0xFFD4D4D6u,
            .inverse_surface = 0xFF282C34u, .inverse_on_surface = 0xFFFAFAFAu,
            .primary = 0xFF4078F2u, .secondary = 0xFFA626A4u, .tertiary = 0xFF0184BCu,
            .error = 0xFFE45649u, .warning = 0xFFC18401u, .success = 0xFF50A14Fu,
            .ansi = {
                0xFFE5E5E6u, 0xFFE45649u, 0xFF50A14Fu, 0xFFC18401u,
                0xFF4078F2u, 0xFFA626A4u, 0xFF0184BCu, 0xFF696C77u,
                0xFFA0A1A7u, 0xFFE45649u, 0xFF50A14Fu, 0xFFC18401u,
                0xFF4078F2u, 0xFFA626A4u, 0xFF0184BCu, 0xFF383A42u
            }
        }
    }
};

int builtin_preset_count(void) {
    return (int)(sizeof(g_builtin_presets) / sizeof(g_builtin_presets[0]));
}

const InspirationPreset *builtin_preset_at(int idx) {
    if (idx < 0 || idx >= builtin_preset_count()) return NULL;
    return &g_builtin_presets[idx];
}

static const char *normalize_preset_alias(const char *name) {
    if (!name || !name[0]) return "vercel-black";
    if (strcasecmp(name, "vercel") == 0 || strcasecmp(name, "vercel-geist") == 0 ||
        strcasecmp(name, "vercel_black") == 0 || strcasecmp(name, "geist") == 0) {
        return "vercel-black";
    }
    if (strcasecmp(name, "catppuccin-mocha") == 0 || strcasecmp(name, "mocha") == 0) {
        return "catppuccin";
    }
    if (strcasecmp(name, "tokyonight") == 0 || strcasecmp(name, "tokyo_night") == 0) {
        return "tokyo-night";
    }
    if (strcasecmp(name, "rosepine") == 0 || strcasecmp(name, "rose_pine") == 0) {
        return "rose-pine";
    }
    if (strcasecmp(name, "onedark") == 0 || strcasecmp(name, "one_dark") == 0) {
        return "one-dark";
    }
    return name;
}

bool resolve_preset(const char *name, InspirationPreset *out) {
    if (!out) return false;
    const char *norm = normalize_preset_alias(name);

    // 1. Check custom user preset in ~/.config/theme/presets/<name>.toml first
    //    so users can even override built-ins if they want!
    char custom_path[DTHEME_BUF_PATH + 128];
    snprintf(custom_path, sizeof(custom_path), "%s/%s.toml", g_paths.presets_dir, norm);
    if (access(custom_path, R_OK) == 0) {
        if (load_custom_preset_file(custom_path, norm, out)) {
            return true;
        }
    }

    // Also allow passing an explicit path to a .toml preset file
    if (strchr(norm, '/') && access(norm, R_OK) == 0) {
        if (load_custom_preset_file(norm, norm, out)) {
            return true;
        }
    }

    // 2. Check built-in presets
    int n = builtin_preset_count();
    for (int i = 0; i < n; i++) {
        if (strcasecmp(g_builtin_presets[i].name, norm) == 0) {
            *out = g_builtin_presets[i];
            return true;
        }
    }

    return false;
}

// ============================================================================
// 4. WALLPAPER FEATURE EXTRACTION
// ============================================================================

typedef struct {
    uint32_t argb;
    uint32_t count;
    Cam16 cam;
    double lstar;
} Cluster;

WallpaperProfile extract_wallpaper_profile(const char *image_path) {
    WallpaperProfile wp = {
        .source_argb = 0xFF0070F3u,
        .h1 = 250.0, .c1 = 60.0, .l1 = 52.0,
        .h2 = 295.0, .c2 = 45.0, .l2 = 48.0,
        .h3 = 185.0, .c3 = 45.0, .l3 = 68.0,
        .is_monochrome = false
    };

    if (!image_path || !image_path[0]) {
        wp.is_monochrome = true;
        return wp;
    }

    int w = 0, h = 0, ch = 0;
    unsigned char *img = stbi_load(image_path, &w, &h, &ch, 3);
    if (!img || w <= 0 || h <= 0) {
        if (img) stbi_image_free(img);
        return wp;
    }

    int tw = w < DTHEME_THUMB_SIZE ? w : DTHEME_THUMB_SIZE;
    int th = h < DTHEME_THUMB_SIZE ? h : DTHEME_THUMB_SIZE;
    int total_px = tw * th;

    static uint32_t bin_counts[32768];
    static uint64_t bin_r[32768], bin_g[32768], bin_b[32768];
    memset(bin_counts, 0, sizeof(bin_counts));
    memset(bin_r, 0, sizeof(bin_r));
    memset(bin_g, 0, sizeof(bin_g));
    memset(bin_b, 0, sizeof(bin_b));

    for (int y = 0; y < th; y++) {
        int sy = (y * h) / th;
        for (int x = 0; x < tw; x++) {
            int sx = (x * w) / tw;
            const unsigned char *p = img + ((size_t)sy * w + sx) * 3;
            int idx = ((p[0] >> 3) << 10) | ((p[1] >> 3) << 5) | (p[2] >> 3);
            bin_counts[idx]++;
            bin_r[idx] += p[0];
            bin_g[idx] += p[1];
            bin_b[idx] += p[2];
        }
    }
    stbi_image_free(img);

    Cluster clusters[128];
    int n_clusters = 0;
    for (int k = 0; k < 128; k++) {
        uint32_t max_c = 0;
        int best_idx = -1;
        for (int i = 0; i < 32768; i++) {
            if (bin_counts[i] > max_c) {
                max_c = bin_counts[i];
                best_idx = i;
            }
        }
        if (best_idx < 0 || max_c == 0) break;

        uint32_t c = bin_counts[best_idx];
        uint32_t r = (uint32_t)(bin_r[best_idx] / c);
        uint32_t g = (uint32_t)(bin_g[best_idx] / c);
        uint32_t b = (uint32_t)(bin_b[best_idx] / c);
        uint32_t argb = 0xFF000000u | (r << 16) | (g << 8) | b;

        clusters[n_clusters].argb = argb;
        clusters[n_clusters].count = c;
        clusters[n_clusters].cam = cam16_from_argb(argb);
        clusters[n_clusters].lstar = lstar_from_argb(argb);
        n_clusters++;

        bin_counts[best_idx] = 0;
    }
    if (n_clusters == 0) return wp;

    double hue_pop[360] = {0};
    double chromatic_pop_sum = 0.0;
    for (int i = 0; i < n_clusters; i++) {
        if (clusters[i].cam.chroma >= 8.0 && clusters[i].lstar >= 8.0 && clusters[i].lstar <= 95.0) {
            int hue = clamp_i((int)floor(clusters[i].cam.hue), 0, 359);
            hue_pop[hue] += clusters[i].count;
            chromatic_pop_sum += clusters[i].count;
        }
    }

    if (chromatic_pop_sum < (double)total_px * 0.015) {
        wp.is_monochrome = true;
        wp.source_argb = 0xFFEDEDEDu;
        return wp;
    }

    double excited_prop[360] = {0};
    for (int h_idx = 0; h_idx < 360; h_idx++) {
        double prop = hue_pop[h_idx] / chromatic_pop_sum;
        for (int j = h_idx - 14; j < h_idx + 16; j++) {
            int nh = (j % 360 + 360) % 360;
            excited_prop[nh] += prop;
        }
    }

    int best_idx = -1;
    double best_score = -1e9;
    double scores[128];
    for (int i = 0; i < n_clusters; i++) {
        double c = clusters[i].cam.chroma;
        double l = clusters[i].lstar;
        if (c < 8.0 || l < 8.0 || l > 95.0) {
            scores[i] = -1e9;
            continue;
        }
        int hue = clamp_i((int)round(clusters[i].cam.hue), 0, 359);
        double prop = excited_prop[hue];
        double prop_score = prop * 100.0 * 0.68;
        double cw = (c < 42.0) ? 0.15 : 0.32;
        double chroma_score = (c - 38.0) * cw;
        double l_pen = (l < 16.0 || l > 88.0) ? -8.0 : 0.0;
        scores[i] = prop_score + chroma_score + l_pen;
        if (scores[i] > best_score) {
            best_score = scores[i];
            best_idx = i;
        }
    }

    if (best_idx < 0) {
        wp.is_monochrome = true;
        wp.source_argb = 0xFFEDEDEDu;
        return wp;
    }

    wp.source_argb = clusters[best_idx].argb;
    wp.h1 = clusters[best_idx].cam.hue;
    double j1 = fmax(12.0, clusters[best_idx].cam.j);
    wp.c1 = clamp_d(clusters[best_idx].cam.chroma * sqrt(50.0 / j1), 54.0, 76.0);
    wp.l1 = clusters[best_idx].lstar;

    // Secondary accent cluster (distinct hue >= 28 deg)
    int sec_idx = -1;
    double sec_score = -1e9;
    for (int i = 0; i < n_clusters; i++) {
        if (scores[i] <= -1e8) continue;
        if (diff_deg(clusters[i].cam.hue, wp.h1) >= 28.0 && scores[i] > sec_score) {
            sec_score = scores[i];
            sec_idx = i;
        }
    }
    if (sec_idx >= 0) {
        wp.h2 = clusters[sec_idx].cam.hue;
        double j2 = fmax(12.0, clusters[sec_idx].cam.j);
        wp.c2 = clamp_d(clusters[sec_idx].cam.chroma * sqrt(50.0 / j2), 42.0, 64.0);
        wp.l2 = clusters[sec_idx].lstar;
    } else {
        wp.h2 = sanitize_deg(wp.h1 + 32.0);
        wp.c2 = clamp_d(wp.c1 * 0.82, 42.0, 62.0);
        wp.l2 = wp.l1;
    }

    // Tertiary accent cluster (distinct from h1 and h2)
    int tert_idx = -1;
    double tert_score = -1e9;
    for (int i = 0; i < n_clusters; i++) {
        if (scores[i] <= -1e8) continue;
        if (diff_deg(clusters[i].cam.hue, wp.h1) >= 28.0 &&
            diff_deg(clusters[i].cam.hue, wp.h2) >= 28.0 &&
            scores[i] > tert_score) {
            tert_score = scores[i];
            tert_idx = i;
        }
    }
    if (tert_idx >= 0) {
        wp.h3 = clusters[tert_idx].cam.hue;
        double j3 = fmax(12.0, clusters[tert_idx].cam.j);
        wp.c3 = clamp_d(clusters[tert_idx].cam.chroma * sqrt(50.0 / j3), 42.0, 64.0);
        wp.l3 = clusters[tert_idx].lstar;
    } else {
        wp.h3 = sanitize_deg(wp.h1 - 45.0);
        wp.c3 = clamp_d(wp.c1 * 0.78, 42.0, 60.0);
        wp.l3 = wp.l1;
    }

    return wp;
}

// ============================================================================
// 5. INSPIRATION-BLENDED PALETTE SOLVER
// ============================================================================

static uint32_t solve_neutral_role(uint32_t preset_argb, const WallpaperProfile *wp,
                                   double max_chroma, double min_dark_l, bool dark,
                                   double strength) {
    strength = clamp_d(strength, 0.0, 1.0);
    if (strength >= 0.999 || wp->is_monochrome) {
        return preset_argb;
    }

    double base_l = lstar_from_argb(preset_argb);
    double wp_l = dark ? fmax(base_l, min_dark_l) : fmin(base_l, 96.5);
    double wp_c = fmin(max_chroma, wp->c1 * 0.28);
    uint32_t wp_neutral = hct_solve_to_argb(wp->h1, wp_c, wp_l);
    return argb_mix_linear(wp_neutral, preset_argb, strength);
}

static SupportColor solve_semantic_role(uint32_t preset_seed, const WallpaperProfile *wp,
                                        bool dark, double strength) {
    strength = clamp_d(strength, 0.0, 1.0);
    uint32_t col;

    if (wp->is_monochrome || strength >= 0.999) {
        col = preset_seed;
    } else {
        // Harmonize preset semantic seed toward wallpaper dominant hue,
        // scaled smoothly by (1.0 - strength).
        double max_rot = (1.0 - strength) * 24.0;
        uint32_t harmonized = blend_harmonize_scaled(preset_seed, wp->source_argb, max_rot);
        Cam16 hcam = cam16_from_argb(harmonized);
        double seed_l = lstar_from_argb(preset_seed);
        uint32_t wp_solved = adaptive_accent_solve(hcam.hue, fmax(50.0, hcam.chroma), seed_l, dark);
        col = blend_chromatic_inspiration(wp_solved, preset_seed, strength);
    }

    Cam16 out_cam = cam16_from_argb(col);
    SupportColor sc;
    hex6_str(col, sc.color);
    strcpy(sc.on_color, dark ? contrast_on_color(col) : "#ffffff");
    if (dark) {
        hex6_str(hct_solve_to_argb(out_cam.hue, out_cam.chroma * 0.45, 18.0), sc.container);
        hex6_str(hct_solve_to_argb(out_cam.hue, fmax(42.0, out_cam.chroma), 88.0), sc.on_container);
    } else {
        hex6_str(hct_solve_to_argb(out_cam.hue, out_cam.chroma * 0.35, 92.0), sc.container);
        hex6_str(hct_solve_to_argb(out_cam.hue, fmax(42.0, out_cam.chroma), 16.0), sc.on_container);
    }
    return sc;
}

static void build_roles_from_profile(const WallpaperProfile *wp_in, const char *mode,
                                     const DthemeConfig *cfg, const InspirationPreset *preset,
                                     ThemeRoles *r) {
    memset(r, 0, sizeof(*r));
    snprintf(r->_mode, sizeof(r->_mode), "%s", mode);
    snprintf(r->_inspiration, sizeof(r->_inspiration), "%s", preset->name);

    WallpaperProfile wp = *wp_in;
    hex6_str(wp.source_argb, r->_source);

    bool dark = (strcmp(mode, "dark") == 0);
    const PresetPalette *pp = dark ? &preset->dark : &preset->light;

    // 1. Neutral Surfaces & Text (per-color strength blended between wallpaper-tinted neutral & preset)
    uint32_t bg_c   = solve_neutral_role(pp->background,         &wp, 14.0,  6.5, dark, effective_strength(cfg, STRENGTH_BACKGROUND));
    uint32_t fg_c   = solve_neutral_role(pp->foreground,         &wp,  7.0, 88.0, dark, effective_strength(cfg, STRENGTH_FOREGROUND));
    uint32_t sf_c   = solve_neutral_role(pp->surface,            &wp, 16.0, 10.0, dark, effective_strength(cfg, STRENGTH_SURFACE));
    uint32_t osf_c  = solve_neutral_role(pp->on_surface,         &wp,  7.0, 92.0, dark, effective_strength(cfg, STRENGTH_ON_SURFACE));
    uint32_t sfv_c  = solve_neutral_role(pp->surface_variant,    &wp, 18.0, 14.0, dark, effective_strength(cfg, STRENGTH_SURFACE_VARIANT));
    uint32_t osfv_c = solve_neutral_role(pp->on_surface_variant, &wp, 11.0, 62.0, dark, effective_strength(cfg, STRENGTH_ON_SURFACE_VARIANT));
    uint32_t out_c  = solve_neutral_role(pp->outline,            &wp, 16.0, 34.0, dark, effective_strength(cfg, STRENGTH_OUTLINE));
    uint32_t outv_c = solve_neutral_role(pp->outline_variant,    &wp, 14.0, 18.0, dark, effective_strength(cfg, STRENGTH_OUTLINE_VARIANT));

    hex6_str(bg_c,   r->background);
    hex6_str(fg_c,   r->on_background);
    hex6_str(sf_c,   r->surface);
    hex6_str(osf_c,  r->on_surface);
    hex6_str(sfv_c,  r->surface_variant);
    hex6_str(osfv_c, r->on_surface_variant);
    hex6_str(out_c,  r->outline);
    hex6_str(outv_c, r->outline_variant);
    hex6_str(pp->inverse_surface,    r->inverse_surface);
    hex6_str(pp->inverse_on_surface, r->inverse_on_surface);
    strcpy(r->shadow, "#000000");
    strcpy(r->scrim,  "#000000");

    // 2. Primary / Secondary / Tertiary Accents
    double s_pri = effective_strength(cfg, STRENGTH_PRIMARY);
    double s_sec = effective_strength(cfg, STRENGTH_SECONDARY);
    double s_ter = effective_strength(cfg, STRENGTH_TERTIARY);

    uint32_t wp_pri, wp_sec, wp_ter;
    if (wp.is_monochrome) {
        wp_pri = dark ? 0xFFEDEDEDu : 0xFF171717u;
        wp_sec = dark ? 0xFFA1A1AAu : 0xFF52525Bu;
        wp_ter = dark ? 0xFF3291FFu : 0xFF0070F3u;
    } else {
        wp_pri = adaptive_accent_solve(wp.h1, wp.c1, wp.l1, dark);
        wp_sec = adaptive_accent_solve(wp.h2, wp.c2, wp.l2, dark);
        wp_ter = adaptive_accent_solve(wp.h3, wp.c3, wp.l3, dark);
    }

    uint32_t pri_c = blend_chromatic_inspiration(wp_pri, pp->primary,   s_pri);
    uint32_t sec_c = blend_chromatic_inspiration(wp_sec, pp->secondary, s_sec);
    uint32_t ter_c = blend_chromatic_inspiration(wp_ter, pp->tertiary,  s_ter);

    hex6_str(pri_c, r->primary);
    strcpy(r->on_primary, contrast_on_color(pri_c));
    hex6_str(sec_c, r->secondary);
    strcpy(r->on_secondary, contrast_on_color(sec_c));
    hex6_str(ter_c, r->tertiary);
    strcpy(r->on_tertiary, contrast_on_color(ter_c));

    Cam16 p_cam = cam16_from_argb(pri_c);
    Cam16 s_cam = cam16_from_argb(sec_c);
    Cam16 t_cam = cam16_from_argb(ter_c);

    if (dark) {
        hex6_str(p_cam.chroma < 5.0 ? 0xFF262626u : hct_solve_to_argb(p_cam.hue, p_cam.chroma * 0.45, 18.0), r->primary_container);
        hex6_str(p_cam.chroma < 5.0 ? 0xFFFAFAFAu : hct_solve_to_argb(p_cam.hue, p_cam.chroma * 0.80, 90.0), r->on_primary_container);
        hex6_str(s_cam.chroma < 5.0 ? 0xFF1F1F22u : hct_solve_to_argb(s_cam.hue, s_cam.chroma * 0.40, 18.0), r->secondary_container);
        hex6_str(s_cam.chroma < 5.0 ? 0xFFE4E4E7u : hct_solve_to_argb(s_cam.hue, s_cam.chroma * 0.75, 90.0), r->on_secondary_container);
        hex6_str(t_cam.chroma < 5.0 ? 0xFF102A4Cu : hct_solve_to_argb(t_cam.hue, t_cam.chroma * 0.40, 18.0), r->tertiary_container);
        hex6_str(t_cam.chroma < 5.0 ? 0xFFD6E8FFu : hct_solve_to_argb(t_cam.hue, t_cam.chroma * 0.75, 90.0), r->on_tertiary_container);
        uint32_t inv_p = p_cam.chroma < 5.0 ? 0xFF171717u : adaptive_accent_solve(p_cam.hue, p_cam.chroma, lstar_from_argb(pri_c), false);
        hex6_str(inv_p, r->inverse_primary);
    } else {
        hex6_str(p_cam.chroma < 5.0 ? 0xFFE4E4E7u : hct_solve_to_argb(p_cam.hue, p_cam.chroma * 0.35, 92.0), r->primary_container);
        hex6_str(p_cam.chroma < 5.0 ? 0xFF09090Bu : hct_solve_to_argb(p_cam.hue, p_cam.chroma * 0.80, 16.0), r->on_primary_container);
        hex6_str(s_cam.chroma < 5.0 ? 0xFFE4E4E7u : hct_solve_to_argb(s_cam.hue, s_cam.chroma * 0.30, 92.0), r->secondary_container);
        hex6_str(s_cam.chroma < 5.0 ? 0xFF18181Bu : hct_solve_to_argb(s_cam.hue, s_cam.chroma * 0.75, 16.0), r->on_secondary_container);
        hex6_str(t_cam.chroma < 5.0 ? 0xFFDBEAFEu : hct_solve_to_argb(t_cam.hue, t_cam.chroma * 0.30, 92.0), r->tertiary_container);
        hex6_str(t_cam.chroma < 5.0 ? 0xFF0C2D6Bu : hct_solve_to_argb(t_cam.hue, t_cam.chroma * 0.75, 16.0), r->on_tertiary_container);
        uint32_t inv_p = p_cam.chroma < 5.0 ? 0xFFEDEDEDu : adaptive_accent_solve(p_cam.hue, p_cam.chroma, lstar_from_argb(pri_c), true);
        hex6_str(inv_p, r->inverse_primary);
    }

    // 3. Semantic Support Colors (Error, Warning, Success)
    SupportColor err = solve_semantic_role(pp->error,   &wp, dark, effective_strength(cfg, STRENGTH_ERROR));
    strcpy(r->error, err.color);
    strcpy(r->on_error, err.on_color);
    strcpy(r->error_container, err.container);
    strcpy(r->on_error_container, err.on_container);

    r->warning = solve_semantic_role(pp->warning, &wp, dark, effective_strength(cfg, STRENGTH_WARNING));
    r->success = solve_semantic_role(pp->success, &wp, dark, effective_strength(cfg, STRENGTH_SUCCESS));

    // 4. 16-Color ANSI Palette (each color0..color15 has its own strength)
    uint32_t err_argb = pp->error, warn_argb = pp->warning, succ_argb = pp->success;
    parse_hex_argb(r->error, &err_argb);
    parse_hex_argb(r->warning.color, &warn_argb);
    parse_hex_argb(r->success.color, &succ_argb);

    uint32_t wp_ansi[16];
    if (dark) {
        wp_ansi[0]  = sf_c;
        wp_ansi[1]  = err_argb;
        wp_ansi[2]  = succ_argb;
        wp_ansi[3]  = warn_argb;
        wp_ansi[4]  = pri_c;
        wp_ansi[5]  = sec_c;
        wp_ansi[6]  = ter_c;
        wp_ansi[7]  = osfv_c;
        wp_ansi[8]  = out_c;
        wp_ansi[9]  = wp.is_monochrome ? pp->ansi[9] : blend_harmonize_scaled(pp->ansi[9], wp.source_argb, 14.0);
        wp_ansi[10] = succ_argb;
        wp_ansi[11] = warn_argb;
        wp_ansi[12] = pri_c;
        wp_ansi[13] = sec_c;
        wp_ansi[14] = ter_c;
        wp_ansi[15] = osf_c;
    } else {
        wp_ansi[0]  = sfv_c;
        wp_ansi[1]  = err_argb;
        wp_ansi[2]  = succ_argb;
        wp_ansi[3]  = warn_argb;
        wp_ansi[4]  = pri_c;
        wp_ansi[5]  = sec_c;
        wp_ansi[6]  = ter_c;
        wp_ansi[7]  = osfv_c;
        wp_ansi[8]  = out_c;
        wp_ansi[9]  = wp.is_monochrome ? pp->ansi[9]  : blend_harmonize_scaled(pp->ansi[9],  wp.source_argb, 14.0);
        wp_ansi[10] = wp.is_monochrome ? pp->ansi[10] : blend_harmonize_scaled(pp->ansi[10], wp.source_argb, 14.0);
        wp_ansi[11] = wp.is_monochrome ? pp->ansi[11] : blend_harmonize_scaled(pp->ansi[11], wp.source_argb, 14.0);
        wp_ansi[12] = argb_darken(pri_c, 0.15);
        wp_ansi[13] = argb_darken(sec_c, 0.15);
        wp_ansi[14] = argb_darken(ter_c, 0.15);
        wp_ansi[15] = osf_c;
    }

    for (int i = 0; i < 16; i++) {
        double st = effective_strength(cfg, (StrengthKey)(STRENGTH_COLOR0 + i));
        bool is_neutral_slot = (i == 0 || i == 7 || i == 8 || i == 15);
        uint32_t final_c = is_neutral_slot
            ? argb_mix_linear(wp_ansi[i], pp->ansi[i], st)
            : blend_chromatic_inspiration(wp_ansi[i], pp->ansi[i], st);
        hex6_str(final_c, r->ansi[i]);
    }
}

void build_roles(const char *wallpaper, const char *mode,
                 const DthemeConfig *cfg, const InspirationPreset *preset,
                 ThemeRoles *r) {
    WallpaperProfile wp = extract_wallpaper_profile(wallpaper);
    build_roles_from_profile(&wp, mode, cfg, preset, r);
}
