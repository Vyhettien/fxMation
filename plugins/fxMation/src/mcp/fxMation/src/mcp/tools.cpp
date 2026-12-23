#include "mcp/tools.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

#include "capture/mp4.h"
#include "capture/render.h"
#include "common/lcd.h"
#include "common/png.h"
#include "mcp/backend_direct.h"
#include "mcp/emulator_lock.h"
#include "mcp/guide.h"

namespace fx {

namespace {

constexpr int kMaxKeys = 64;
constexpr int kMaxRead = 256;
// Short form of "Recording rules" in kSpec, for the two recording tools.
constexpr const char* kRecordingRules =
    "Rules for a video meant for the user: (1) plan every step's whole key sequence before action=start "
    "(try unsure parts without recording): every key pressed while recording is in the video, so do not "
    "explore or fix mistakes then. (2) One fx_press call per result to show (each result plays 1.5 s). "
    "(3) Start right before the first key, stop right after the last result. The video has no idle time: "
    "each key plays 0.35 s, waits between calls are cut, and it has no length limit.";

// The "png" keylog format of the two recording tools ("jpg" is kept as a silent alias that also writes .png).
constexpr const char* kKeylogFormat =
    "Format \"png\" (only when the user asks for a key log): a lossless PNG picture with one row per fx_press (or fx_reset) "
    "call, its key caps and the screen it ended on, under the optional title; [\"png\"] alone records no video.";
constexpr int kMaxTitle = 2000;  // characters of a key log title: the problem statement, verbatim

// Tool-level failure: reported to the model as isError, not as a protocol error.
struct ToolError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

json text_item(const std::string& s) { return {{"type", "text"}, {"text", s}}; }

// ok({item}) is a one-element array under clang, but MSVC copy-initializes the parameter from the single
// json (CWG 1467), so the item arrives as an object. MCP content is always an array.
json ok(json content) {
    if (!content.is_array()) content = json::array({std::move(content)});
    return {{"content", std::move(content)}, {"isError", false}};
}

json fail(const std::string& message) { return {{"content", {text_item(message)}}, {"isError", true}}; }

int int_arg(const json& args, const char* key, int def, int lo, int hi) {
    if (!args.contains(key)) return def;
    const json& v = args[key];
    if (!v.is_number_integer()) throw ToolError(std::string(key) + " must be an integer");
    const long long x = v.get<long long>();
    if (x < lo || x > hi)
        throw ToolError(std::string(key) + " must be between " + std::to_string(lo) + " and " + std::to_string(hi));
    return int(x);
}

bool bool_arg(const json& args, const char* key, bool def) {
    if (!args.contains(key)) return def;
    if (!args[key].is_boolean()) throw ToolError(std::string(key) + " must be true or false");
    return args[key].get<bool>();
}

// Accepts 63488, "63488", "0xF800" or "F800h".
uint32_t address_arg(const json& args) {
    if (!args.contains("address")) throw ToolError("address is required");
    const json& v = args["address"];
    if (v.is_number_unsigned() || v.is_number_integer()) {
        const long long a = v.get<long long>();
        if (a < 0 || a > 0xFFFFF) throw ToolError("address out of range (max 0xFFFFF)");
        return uint32_t(a);
    }
    if (v.is_string()) {
        std::string s = v;
        int base = 10;
        if (s.size() > 2 && (s.rfind("0x", 0) == 0 || s.rfind("0X", 0) == 0)) { s = s.substr(2); base = 16; }
        else if (!s.empty() && (s.back() == 'h' || s.back() == 'H')) { s.pop_back(); base = 16; }
        // Only digits of the base: no sign, no spaces, nothing after the number.
        auto digit_ok = [&](char c) {
            const auto u = static_cast<unsigned char>(c);
            return base == 16 ? std::isxdigit(u) != 0 : std::isdigit(u) != 0;
        };
        if (s.empty() || !std::all_of(s.begin(), s.end(), digit_ok))
            throw ToolError("address must be a number like 0xF800");
        // A well-formed but too large number gets the same message as an integer that is too large.
        uint32_t a = 0;
        for (const char c : s) {
            const auto u = static_cast<unsigned char>(c);
            a = a * uint32_t(base) + uint32_t(std::isdigit(u) ? u - '0' : std::tolower(u) - 'a' + 10);
            if (a > 0xFFFFF) throw ToolError("address out of range (max 0xFFFFF)");
        }
        return a;
    }
    throw ToolError("address must be a number or a hex string");
}

std::string string_arg(const json& args, const char* key) {
    if (!args.contains(key)) return {};
    if (!args[key].is_string()) throw ToolError(std::string(key) + " must be a string");
    return args[key].get<std::string>();
}

// Key name as shown in captions: the keylog name without brackets.
std::string caption_label(const KeyDef& k) {
    std::string n = k.name;
    if (n.size() >= 2 && n.front() == '[' && n.back() == ']') n = n.substr(1, n.size() - 2);
    return n;
}

json annotations(bool read_only, bool destructive, bool idempotent) {
    return {{"readOnlyHint", read_only}, {"destructiveHint", destructive},
            {"idempotentHint", idempotent}, {"openWorldHint", false}};
}

const char* kSpec =
R"SPEC(# fx-580VN X Emulator via fxMation-mcp

Every key sequence below was run on the emulator (Math input, English menus). The full, sourced
guides are the fxmation://guide resources (files src/guide/fxMation-*.md in the plugin): start with
fxmation://guide, then read the one for the mode you need (fxmation://guide/setup,
fxmation://guide/mode-table, ...).

## Screen
- 192x63 dot matrix plus 20 status icons, read from VRAM at 0xF800-0xFFFF (64 rows x 32 bytes).
- Row 0: icons S A M STO Math D R G FIX SCI E i ∠ ⇩ ◀ ▼ ▲ ▶ ▌▌ ☀ (bit 0 of bytes 00,01,02,03,05,06,07,08,09,0A,0B,0C,0D,0F,10,11,12,13,15,16).
- Rows 1-63, bytes 0-23: dots, bit 7 = leftmost, 1 = dark.
- After a calculation the input is on the top line and the result is right-aligned on the bottom line.

## Keys
- Names are the emulator's keylog names without brackets: SHIFT ALPHA MENU ON Up Down Left Right OPTN CALC
  Integral x d/c "Square Root" x^2 ^ log(a,b) ln (-) ''" x^-1 sin cos tan STO ENG ( ) S<>D M+
  7 8 9 DEL AC 4 5 6 * / 1 2 3 + - 0 . *10^x Ans =
- Aliases: × mul, ÷ div, − minus, √ sqrt, exe (=), neg ((-)), exp (*10^x).
- SHIFT / ALPHA are separate key presses before the key they modify (e.g. ["SHIFT", "sin"] = sin⁻¹).
- (-) is the sign of a number, - is subtraction; x is the variable, * multiplies.
- Shifted functions: π SHIFT *10^x, e ALPHA *10^x, e^□ SHIFT ln, 10^□ SHIFT log(a,b), log₁₀( SHIFT (-),
  d/dx SHIFT Integral, Σ SHIFT x, Π ALPHA x, Abs SHIFT (, nPr SHIFT *, nCr SHIFT /, x! SHIFT x^-1,
  Int ALPHA +, Intg ALPHA -, GCD ALPHA *, LCM ALPHA /, comma SHIFT ), "=" in an equation ALPHA CALC,
  SOLVE SHIFT CALC, decimal result SHIFT = (instead of =), prime factors of a result SHIFT ''".
- Variables: A ALPHA (-), B ALPHA ''", C ALPHA x^-1, D ALPHA sin, E ALPHA cos, F ALPHA tan, y ALPHA ),
  z ALPHA S<>D, M ALPHA M+. STO then the key without ALPHA stores the last result (STO (-) = A).
- sin, cos, tan, ln and functions like Int( open a bracket; close it with ")" (2 cos x ) + x).
- Math input (the "Math" icon): templates (Square Root, ^, d/c, Integral, log(a,b), Abs, Σ, Π) keep the
  cursor in their box until Right: Square Root 4 Right + 5 = gives 7, Square Root 4 + 5 = gives 3.
  Box order: d/c numerator Down denominator; log(a,b) base, argument; Integral f, lower, upper;
  d/dx f, point; Σ/Π term, first, last. Matrix, Vector, Statistics and Distribution use linear input:
  functions are closed with ")" and Right does not leave them.
- Multiplication without × binds tighter than ÷: 6 / 2 ( 1 + 2 ) = gives 1.
- S<>D cycles fraction -> recurring decimal (0.(142857)) -> decimal. SHIFT = gives the decimal at once.
- AC clears the input and interrupts a long calculation. AC Left reopens the last expression.
  ON resets the emulated CPU (fx_reset) and keeps the settings.
)SPEC"
R"SPEC(
## SETUP (SHIFT MENU)
- 4 pages (Down for the next): 1 Input/Output, 2 Angle Unit, 3 Number Format, 4 Engineer Symbol |
  Down: 1 Fraction Result, 2 Complex, 3 Statistics, 4 Equation/Func | Down Down: 1 Table, 2 Recurring Dec,
  3 Decimal Mark, 4 Digit Separator | Up: 1 Language, 2 Contrast. Each item opens a list; pick a digit.
- Angle unit: AC SHIFT MENU 2, then 1 Degree, 2 Radian or 3 Gradian, then AC. The "D"/"R"/"G" icon shows
  it. Calculus (d/dx, ∫, limits) and trigonometry with π need Radian; Degree gives wrong values silently.
- Fix n decimals: AC SHIFT MENU 3 1 n AC; back: AC SHIFT MENU 3 3 1 AC (Norm 1). Fix applies to decimals:
  1 0 0 / 7 = still shows 100/7, 1 0 0 / 7 SHIFT = shows 14.286 with Fix 3.
- Statistics frequency column: on AC SHIFT MENU Down 3 1 AC, off AC SHIFT MENU Down 3 2 AC.
- Table: SHIFT MENU Down Down 1, then 1 f(x) only (45 rows) or 2 f(x),g(x) (30 rows, default).
- Put back every setting you change.

## Modes (MENU)
12 modes. MENU then the mode's key selects it directly, whichever menu page is shown:
1 Calculate, 2 Complex, 3 Base-N, 4 Matrix, 5 Vector, 6 Statistics, 7 Distribution, 8 Table,
9 Equation/Func, A Inequality = key (-), B Verify = key ''", C Ratio = key x^-1.
- On a setup screen (e.g. "Define Matrix") MENU alone is ignored: press AC first. AC MENU 1 always
  returns to normal calculation. Menu choices and sizes are one digit with no = after it.
- Table: MENU 8 AC (clears the old f(x)), type f(x) then =, = to skip g(x), then Start = End = Step =, and
  = once more. Down scrolls; Right then Up/Down on a value shows it in full on the bottom line.
  A table only samples the step points.
- Equation/Func: MENU 9, then 1 (simultaneous, 2-4 unknowns) or 2 (polynomial, degree 2-4), each
  coefficient followed by =, and = once more for the first solution; = again for the next one. Complex
  roots are listed too, and after the roots a polynomial shows its extrema exactly ("Local Max of
  y=ax³+bx²+cx+d", x=, y=, then Local Min). MENU 9 2 3 1 = (-) 1 = (-) 4 = 1 = = gives
  x₁=2.46050487, x₂, x₃, then Local Max x=(1-√13)/3, y=(-11+26√13)/27, Local Min x=(1+√13)/3.
  A quadratic shows its vertex: MENU 9 2 2 1 = (-) 4 = 3 = = then = = = gives 3, 1, "Min of
  y=ax²+bx+c" x=2, y=-1.
- Inequality: MENU (-), degree 2-4, the form (1: > 0, 2: < 0, 3: ≥ 0, 4: ≤ 0), then the coefficients:
  MENU (-) 3 2 1 = (-) 6 = 1 1 = (-) 6 = = gives x<1, 2<x<3.
- Verify: MENU ''", type both sides with a relation, then =; the screen shows True or False. The relation
  comes from OPTN: 1 =, 2 ≠, 3 >, 4 <, 5 ≥, 6 ≤ (ALPHA CALC also types "="). MENU ''" 2 OPTN 4 3 = gives
  True.
- Ratio: MENU x^-1, 1 (A:B=X:D) or 2 (A:B=C:X), then the three values each followed by =, then =.
- Base-N: starts in Dec. After a result, ^ = HEX, log(a,b) = BIN, ln = OCT, x^2 = DEC.
- Send key presses one call at a time; parallel fx_press calls race each other.
)SPEC"
R"SPEC(
## Functions of x and calculus (Radian; f(x) = 2cos x + x)
- CALC: type an expression in x, CALC, the value, then = twice (the first = stores the value, the second
  computes). AC 2 cos x ) + x CALC 0 = = gives 2; then CALC SHIFT *10^x / 2 = = gives ½π.
- d/dx at a point: AC SHIFT Integral 3 x x^2 - 5 x + 2 Right 2 = gives 7.
- Check a claimed derivative (or antiderivative F: d/dx F - f): put x in the point box, subtract the claim,
  CALC at a few points. AC SHIFT Integral 2 cos x ) + x Right x Right - ( 2 sin x ) + 1 ) CALC 1 = =
  gives -3.365883939, so f'(x) = 2sin x + 1 is false.
- SOLVE: an equation with ALPHA CALC as "=" (or an expression, solved for = 0), SHIFT CALC, a start value,
  = twice. It returns one root near the start, stores it in x and shows L-R. AC 1 - 2 sin x ) SHIFT CALC
  0 . 5 = = gives x=0.5235987756 (π/6). SOLVE on a d/dx template is unreliable (sometimes "Cannot
  Solve"): differentiate by hand, check with d/dx, then SOLVE. The variable highlighted at the last = is
  solved (the last prompt unless you press Up).
- Max/min on [a; b]: table to see where, SOLVE the derivative, then f at the root minus the claim:
  AC 2 cos x ) + x - ( Square Root 3 Right + SHIFT *10^x / 6 ) CALC SHIFT *10^x / 6 = = gives 0.
- Sign of f': MENU 8 AC SHIFT Integral x ^ 3 Right - 3 x Right x Right = = (-) 3 = 3 = 1 = = lists
  24 9 0 -3 0 9 24.
- Limits: CALC at a ± 10⁻⁶ or ±10⁹ (larger loses precision). AC d/c x x^2 - 4 Down x - 2 Right
  CALC 2 + 1 *10^x (-) 6 = = gives 4.000001 (limit 4). Exactly at the point: Math ERROR.
- Integrals: AC Integral x x^2 Right 0 Right 3 = gives 9. F(5) from F(1) = 2 and F' = 2/√(2x-1):
  AC 2 + Integral d/c 2 Down Square Root 2 x - 1 Right Right Right 1 Right 5 = gives 6. Area: split
  ∫|f - g| at the intersections. Volume about Ox: π∫f². Integrals take seconds: fx_wait_idle.
- Parameter inside an integral: name it y (ALPHA )), SHIFT CALC asks x (any value), then y (start), and
  the last = solves for y: ∫₀^{π/2} x(cos x + 2y) dx - (2π² + π/2 - 1) with SHIFT CALC 0 = 0 = = gives y=8.
- Σ x² for 1..10: AC SHIFT x x x^2 Right 1 Right 1 0 = gives 385. Π x for 1..6: AC ALPHA x x Right 1
  Right 6 = gives 720. Recurrence: AC 1 = then 2 Ans + 1 = and = for each next term.
)SPEC"
R"SPEC(
## Probability and statistics
- 10P4: AC 1 0 SHIFT * 4 = (5040); 10C4: SHIFT / (210); 5!: AC 5 SHIFT x^-1 = (120).
- Distribution: MENU 7, page 1: 1 Normal PD, 2 Normal CD, 3 Inverse Normal, 4 Binomial PD; Down page 2:
  1 Binomial CD, 2 Poisson PD, 3 Poisson CD. Binomial/Poisson first ask 1 List or 2 Variable. Then each
  parameter followed by =, and = once more. Orders: Normal PD x, σ, μ; Normal CD lower, upper, σ, μ;
  Inverse Normal area, σ, μ; Binomial x, N, p. Labels: p= (Normal PD), P= (CD and Binomial), xInv=.
  MENU 7 1 0 = 1 = 0 = = gives p=0.3989422804; MENU 7 4 2 2 = 4 = 0 . 5 = = gives P=0.375;
  MENU 7 Down 1 2 2 = 4 = 0 . 5 = = gives P=0.6875 (P(X ≤ 2)). MENU 7 5 does nothing.
  The result stays in Ans across modes: P(X ≥ 3) = 1 - P(X ≤ 2) is AC MENU 1 AC 1 - Ans = afterwards.
- Total probability and Bayes: compute P(B), STO (-) (stores in A), then divide by ALPHA (-):
  AC 0 . 1 * 0 . 1 + 0 . 9 * 0 . 9 = STO (-) then AC 0 . 9 * 0 . 9 / ALPHA (-) = gives 81/82.
- Statistics: MENU 6, pick the type (1 1-Variable, 2 y=a+bx, 3 y=a+bx+cx², 4 y=a+b·ln(x); Down: 1
  y=a·e^(bx), 2 y=a·b^x, 3 y=a·x^b, 4 y=a+b/x), type each value followed by =, Down Right jumps from the
  end of the x column to the first y (or Freq), then OPTN 3 (1-Variable Calc) or OPTN 4 (Regression /
  Statistics Calc). Down shows the next page of results (sx, n, min, Q1, Med, Q3, then max).
  MENU 6 2 1 = 2 = 3 = Down Right 3 = 5 = 7 = OPTN 4 gives a=1, b=2, r=1.
- Single values in an expression: after AC, OPTN Down then 1 Summation, 2 Variable (1 x̄, 3 σx),
  3 Min/Max, 4 Norm Dist (1-variable) or Regression (4 x̂, 5 ŷ, typed after the known value). With the
  data above AC 4 OPTN Down 4 5 = gives 9; for 2, 4, 6: AC OPTN Down 2 3 / OPTN Down 2 1 = gives σx/x̄.
- Turning the frequency column on or off clears the data: set it before typing.
- Grouped data: frequency column on, class midpoints as x, counts as Freq. Midpoints 5, 15, 25 with
  counts 2, 5, 3 give x̄=16, σx=7 (σ²x=49), sx=7.378647874, Med=15. The Vietnamese textbook divides the
  variance by n (use σx) and interpolates the median/quartiles/mode inside the class (Me=16 here): use
  the formula, not Med/Q1/Q3.

## Complex numbers (MENU 2) and vectors (MENU 5)
- ENG types i. ( 1 + 2 ENG ) * ( 3 - ENG ) = gives 5+5i. SHIFT ( 3 + 4 ENG Right = gives 5.
  OPTN: 1 Argument, 2 Conjugate, 3 Real Part, 4 Imaginary Part; Down: 1 ▶r∠θ, 2 ▶a+bi.
  OPTN 1 1 + ENG ) = gives 45 in Degree; 1 + ENG OPTN Down 1 = gives √2∠45.
- Linear equation in z and z̄: write z as x and CALC at 1000 + 100i, then read the coefficients from the
  digits: ( 2 - 3 ENG ) x + ( 4 + ENG ) OPTN 2 x ) + ( 1 + 3 ENG ) x^2 CALC 1 0 0 0 + 1 0 0 ENG = =
  gives 6392-2194i. With a = 1000, b = 100 that reads 6a+4b-8 and -2a-2b+6; for the unknown z = a+bi
  both must be 0, so z = -2+5i (CALC (-) 2 + 5 ENG = = gives 0).
- Vectors: MENU 5 1 (VctA) 3 (dimension) then the coordinates each with =, then AC. More: OPTN 1 then 2
  (VctB), 3 (VctC), 4 (VctD). OPTN: 3-6 VctA-VctD; Down: 1 VctAns, 2 Dot Product, 3 Angle, 4 Unit Vector.
  Cross product is *, length is SHIFT ( ... ). Vectors are lost when Vector mode is left.
  With VctA=(1,2,3), VctB=(4,5,6), VctC=(1,0,0): OPTN 3 OPTN Down 2 OPTN 4 = gives 32; OPTN 3 * OPTN 4 =
  gives (-3,6,-3); OPTN Down 3 OPTN 3 SHIFT ) OPTN 4 ) = gives 12.93315449 (Degree);
  SHIFT ( ( OPTN 3 * OPTN 4 ) OPTN Down 2 OPTN 5 ) / 6 = gives 0.5 (tetrahedron volume).
  Point-line distance |AM x u|/|u| with VctA=AM, VctB=u: SHIFT ( OPTN 3 * OPTN 4 ) / SHIFT ( OPTN 4 ) =.
  Skew lines |(u x v).MN|/|u x v| with VctA=u, VctB=v, VctC=MN:
  SHIFT ( ( OPTN 3 * OPTN 4 ) OPTN Down 2 OPTN 5 ) / SHIFT ( OPTN 3 * OPTN 4 ) =.
- Matrix: MENU 4 1 2 2 (MatA, 2x2), elements with =, AC, then OPTN Down 2 OPTN 3 ) = gives Det(MatA).

## Errors
- Syntax ERROR: a stray operator, a template in linear input. Math ERROR: outside a function's domain
  (0/0). Cannot Solve: no root from that start value. Dimension ERROR: vector/matrix not defined.
  On an error screen AC cancels; Left or Right returns to the expression at the error.
- A missing ")" at the very end is added silently; a missing inner ")" changes the meaning without an
  error. Close every bracket.
)SPEC"
R"SPEC(
## Snapshots and recordings
- fx_snapshot saves the screen as a PNG file (LCD dots scaled, lit icons on top) and returns its path.
- fx_record {"action":"start"} starts recording the screen; every change is kept, and fx_press /
  fx_reset add the pressed keys as captions under the LCD. {"action":"stop"} writes the GIF and/or MP4
  and returns the paths; {"action":"status"} reports progress. MP4 needs ffmpeg (FX_FFMPEG or PATH).
- Recording reads the screen memory only, from its own thread; it does not slow down key presses.
  Playback has no idle time: each key's screens play key_hold_ms (default 350) in total and the screen
  at the end of each fx_press call (the result) result_hold_ms (default 1500); waits between calls,
  thinking time included, are cut. key_hold_ms 0 keeps real time. To show several results, end one
  fx_press call on each.
- fx_record_device (same actions and options, no scale/icons) films the whole calculator instead:
  the face with the LCD in place, each pressed key lit briefly, the keys below (644x1302).
  It runs independently of fx_record. The calculator face and status icons are fxMation's own
  pictures, built into the plugin: neither recorder needs anything else installed.
- Key log picture, only when the user asks for one: add "png" to formats (formats ["png"] alone =
  no video; "jpg" is kept as a silent alias that also writes .png) and give the problem statement as
  the title, verbatim (several lines and A-D choices are fine, up to 2000 characters). It is a lossless
  dark .png: the problem on top in a panel labelled "Đề bài" (or
  "Problem" when language.captions is "en"), the picture widening for a long one before it wraps; then
  each fx_press (or fx_reset) call of the recording is a row of key caps (SHIFT/ALPHA combinations as
  one coloured cap) with the screen that call ended on to its right. One recording per problem gives one picture per
  problem; one fx_press call per result keeps its rows readable.
- Files go to the captures folder (FX_CAPTURES, else captures_dir of config/fx-settings.json, else
  Documents/fxMation/captures) unless a path is given; existing files are never overwritten.

## Recording rules (a video meant for the user)
- Plan first: before {"action":"start"}, work out every step and its whole key sequence: look at the
  screen, set the mode and angle unit, and try any sequence you are not sure of without recording.
  Do not think, explore, read the spec or fix mistakes while recording: every key is in the video.
- One fx_press call per result to show (each result plays result_hold_ms). Start right before the first
  key, stop right after the last result.
- No length limit and no idle time: each key plays key_hold_ms (0.35 s), waits between calls and the
  time before stop are cut, so stopping fx_record and fx_record_device one after the other is fine.
- The stop result gives the video length. When a step went wrong during the take, record it again from
  the start and give the user only the good take.

## Headless (fx_headless)
- fx_headless {"action":"hide"} moves the emulator window off-screen (no taskbar button); keys, screen
  reads, snapshots and recordings work as before. Hide it before making pictures or videos of a
  solution so the calculator does not cover the user's screen; {"action":"show"} brings it back when
  the user wants to watch; {"action":"status"} tells where it is. The server shows a window it hid
  again when it exits. fx_status mentions an off-screen window.

## Memory (fx_read_memory)
- 0xD000-0xEFFF user RAM, 0xF000-0xF7FF SFRs, 0xF800-0xFFFF VRAM.
- 0x48E00 mailbox: 1 = firmware waits for a key.
)SPEC";

}  // namespace

bool memory_range_allowed(uint32_t addr, uint32_t n) {
    const uint64_t end = uint64_t(addr) + n;
    return n > 0 && ((addr >= 0xD000 && end <= 0x10000) || (addr >= 0x48E00 && end <= 0x4B800));
}

capture::Recorder::ReaderFactory FxTools::default_reader() {
    return [] { return std::make_unique<DirectBackend>(false); };
}

std::string FxTools::instructions() {
    return "Controls a running CASIO fx-580VN X Emulator. Press keys with fx_press (names like "
           "\"AC\", \"1\", \"+\", \"=\", \"SHIFT\", \"sin\"); it returns a PNG of the 192x63 LCD after the "
           "keys, so read the answer from that image. Start a new calculation with AC. Read fxmation://config "
           "first (the user's wishes, not the calculator's state: setup to enforce, languages, variables). "
           "Before changing any setting or mode, note the status icons and the mode you found; when done, "
           "if setup.restore is true, put that state back exactly (SETUP keys: fxmation://guide/setup). "
           "Read fxmation://spec "
           "for key names, modes and the memory map, and fxmation://guide (then fxmation://guide/<mode>) "
           "for verified recipes and what to do when a problem is hard. Plan the whole key sequence before "
           "pressing. "
           "Videos (fx_record, fx_record_device) follow the recording rules: plan every key first, one "
           "fx_press per result, start right before the first key, stop right after the last result. "
           "fx_headless hide keeps the emulator window off the user's screen while you make pictures or "
           "videos; fx_headless show brings it back.";
}

json FxTools::list_tools() {
    const std::string keys = key_names_list();
    return json::array({
        {{"name", "fx_press"},
         {"title", "Press calculator keys"},
         {"description", "Press keys in order on the fx-580VN X, waiting for the calculator after each key, "
                         "then return the screen. Key names: " + keys +
                         ". Brackets and case are optional; aliases: × ÷ − √ exe neg exp."},
         {"inputSchema",
          {{"type", "object"},
           {"properties",
            {{"keys", {{"type", "array"}, {"items", {{"type", "string"}}}, {"minItems", 1}, {"maxItems", kMaxKeys},
                       {"description", "Key names in press order, e.g. [\"AC\",\"1\",\"+\",\"2\",\"=\"]"}}},
             {"timeout_ms", {{"type", "integer"}, {"minimum", 100}, {"maximum", 60000}, {"default", 5000},
                             {"description", "Max wait for the calculator after each key"}}},
             {"screen", {{"type", "boolean"}, {"default", true}, {"description", "Return the screen afterwards"}}},
             {"scale", {{"type", "integer"}, {"minimum", 1}, {"maximum", 8}, {"default", 3}}}}},
           {"required", {"keys"}}}},
         {"annotations", annotations(false, false, false)}},
        {{"name", "fx_screen"},
         {"title", "Read the calculator screen"},
         {"description", "Return the current LCD as a PNG (192x63 dots, scaled) plus the lit status icons. "
                         "ascii=true also returns the dots as text: 63 rows of 192 characters (# dark, . light), "
                         "blank rows included."},
         {"inputSchema",
          {{"type", "object"},
           {"properties",
            {{"scale", {{"type", "integer"}, {"minimum", 1}, {"maximum", 8}, {"default", 3}}},
             {"ascii", {{"type", "boolean"}, {"default", false}}}}}}},
         {"annotations", annotations(true, false, true)}},
        {{"name", "fx_status"},
         {"title", "Connection status"},
         {"description", "Whether the emulator is connected, its process id, CPU state and whether it waits for a key."},
         {"inputSchema", {{"type", "object"}, {"properties", json::object()}}},
         {"annotations", annotations(true, false, true)}},
        {{"name", "fx_wait_idle"},
         {"title", "Wait until idle"},
         {"description", "Wait until the calculator finishes working and waits for a key (useful after a long calculation)."},
         {"inputSchema",
          {{"type", "object"},
           {"properties", {{"timeout_ms", {{"type", "integer"}, {"minimum", 0}, {"maximum", 60000}, {"default", 5000}}}}}}},
         {"annotations", annotations(true, false, true)}},
        {{"name", "fx_reset"},
         {"title", "Reset (ON key)"},
         {"description", "Press ON: the emulator resets the calculator CPU. Clears the current input and screen. Returns once "
                         "the calculator restarted (blank screen, then ready for keys, ~3 s); an error if it did not."},
         {"inputSchema",
          {{"type", "object"},
           {"properties", {{"timeout_ms", {{"type", "integer"}, {"minimum", 500}, {"maximum", 60000}, {"default", 10000}}}}}}},
         {"annotations", annotations(false, true, true)}},
        {{"name", "fx_read_memory"},
         {"title", "Read emulator memory"},
         {"description", "Read up to 256 bytes of the calculator's data memory as a hex dump. Allowed: "
                         "0xD000-0xFFFF (RAM, SFR, VRAM) and 0x48E00-0x4B7FF (exe mailbox area)."},
         {"inputSchema",
          {{"type", "object"},
           {"properties",
            {{"address", {{"type", {"integer", "string"}}, {"description", "e.g. 63488 or \"0xF800\""}}},
             {"length", {{"type", "integer"}, {"minimum", 1}, {"maximum", kMaxRead}, {"default", 16}}}}},
           {"required", {"address"}}}},
         {"annotations", annotations(true, false, true)}},
        {{"name", "fx_snapshot"},
         {"title", "Save a screenshot"},
         {"description", "Save the current calculator screen as a PNG file (LCD dots scaled, lit status icons "
                         "on top) and return its path. Files go to the captures folder unless path is given; "
                         "an existing file is never overwritten."},
         {"inputSchema",
          {{"type", "object"},
           {"properties",
            {{"path", {{"type", "string"}, {"description", "Output .png file; relative = inside the captures folder"}}},
             {"scale", {{"type", "integer"}, {"minimum", 1}, {"maximum", 8}, {"default", 4}}},
             {"icons", {{"type", "boolean"}, {"default", true}, {"description", "Draw the lit status icons above the dots"}}},
             {"image", {{"type", "boolean"}, {"default", false}, {"description", "Also return the PNG inline"}}}}}}},
         {"annotations", annotations(false, false, false)}},
        {{"name", "fx_record"},
         {"title", "Record the screen (GIF / MP4 / key log PNG)"},
         {"description", "Record the calculator screen. action=start begins (every screen change is kept; keys "
                         "pressed with fx_press/fx_reset appear as captions under the LCD), action=stop writes the "
                         "files and returns the paths, action=status reports progress. MP4 needs ffmpeg. "
                         "Default formats: gif, plus mp4 when ffmpeg is found. " + std::string(kKeylogFormat) + " " +
                         std::string(kRecordingRules)},
         {"inputSchema",
          {{"type", "object"},
           {"properties",
            {{"action", {{"type", "string"}, {"enum", {"start", "stop", "status"}}}},
             {"formats", {{"type", "array"}, {"items", {{"type", "string"}, {"enum", {"gif", "mp4", "png"}}}},
                          {"minItems", 1}, {"maxItems", 3}, {"uniqueItems", true}}},
             {"path", {{"type", "string"}, {"description", "Output file without extension (or with .gif/.mp4/.png); "
                                                           "relative = inside the captures folder"}}},
             {"title", {{"type", "string"}, {"maxLength", kMaxTitle},
                        {"description", "The problem statement, verbatim (several lines and choices allowed), "
                                        "heading the png key log"}}},
             {"scale", {{"type", "integer"}, {"minimum", 1}, {"maximum", 8}, {"default", 3}}},
             {"fps", {{"type", "integer"}, {"minimum", 1}, {"maximum", 60}, {"default", 30}, {"description", "MP4 frame rate"}}},
             {"icons", {{"type", "boolean"}, {"default", true}}},
             {"captions", {{"type", "boolean"}, {"default", true}, {"description", "Show the pressed keys under the LCD"}}},
             {"key_hold_ms", {{"type", "integer"}, {"minimum", 0}, {"maximum", 5000}, {"default", 350},
                              {"description", "Playback shows each key's screens this long in total; waits "
                                              "are cut (no idle time); 0 = real time"}}},
             {"result_hold_ms", {{"type", "integer"}, {"minimum", 0}, {"maximum", 10000}, {"default", 1500},
                                 {"description", "Playback shows the screen at the end of each fx_press call (its "
                                                 "result) this long; 0 = like any other key"}}},
             {"max_seconds", {{"type", "integer"}, {"minimum", 1}, {"maximum", 3600}, {"default", 600},
                              {"description", "Capturing stops by itself after this"}}}}},
           {"required", {"action"}}}},
         {"annotations", annotations(false, false, false)}},
        {{"name", "fx_record_device"},
         {"title", "Record the whole calculator (GIF / MP4)"},
         {"description", "Like fx_record, but films the whole calculator: its face with the LCD in place, each key "
                         "pressed with fx_press/fx_reset lit briefly, and the pressed keys in a strip below (644x1302). "
                         "Draws fxMation's built-in calculator face. Runs independently of fx_record (both can record "
                         "at once). " + std::string(kKeylogFormat) + " " + std::string(kRecordingRules)},
         {"inputSchema",
          {{"type", "object"},
           {"properties",
            {{"action", {{"type", "string"}, {"enum", {"start", "stop", "status"}}}},
             {"formats", {{"type", "array"}, {"items", {{"type", "string"}, {"enum", {"gif", "mp4", "png"}}}},
                          {"minItems", 1}, {"maxItems", 3}, {"uniqueItems", true}}},
             {"path", {{"type", "string"}, {"description", "Output file without extension (or with .gif/.mp4/.png); "
                                                           "relative = inside the captures folder"}}},
             {"title", {{"type", "string"}, {"maxLength", kMaxTitle},
                        {"description", "The problem statement, verbatim (several lines and choices allowed), "
                                        "heading the png key log"}}},
             {"fps", {{"type", "integer"}, {"minimum", 1}, {"maximum", 60}, {"default", 30}, {"description", "MP4 frame rate"}}},
             {"captions", {{"type", "boolean"}, {"default", true}, {"description", "Show the pressed keys below the calculator"}}},
             {"key_hold_ms", {{"type", "integer"}, {"minimum", 0}, {"maximum", 5000}, {"default", 350},
                              {"description", "Playback shows each key's screens this long in total; waits "
                                              "are cut (no idle time); 0 = real time"}}},
             {"result_hold_ms", {{"type", "integer"}, {"minimum", 0}, {"maximum", 10000}, {"default", 1500},
                                 {"description", "Playback shows the screen at the end of each fx_press call (its "
                                                 "result) this long; 0 = like any other key"}}},
             {"max_seconds", {{"type", "integer"}, {"minimum", 1}, {"maximum", 3600}, {"default", 600},
                              {"description", "Capturing stops by itself after this"}}}}},
           {"required", {"action"}}}},
         {"annotations", annotations(false, false, false)}},
        {{"name", "fx_headless"},
         {"title", "Hide or show the emulator window"},
         {"description", "Headless mode. action=hide moves the emulator window off-screen and out of the taskbar: "
                         "keys, screen reads, snapshots and recordings keep working, so pictures and videos of a "
                         "solution can be made without covering the user's screen. action=show brings it back "
                         "where it was (or to the top-left of the main screen). action=status reports whether it "
                         "is on screen and its rect. The server shows a window it hid again when it exits."},
         {"inputSchema",
          {{"type", "object"},
           {"properties", {{"action", {{"type", "string"}, {"enum", {"hide", "show", "status"}}}}}},
           {"required", {"action"}}}},
         {"annotations", annotations(false, false, true)}},
    });
}

json FxTools::call_tool(const std::string& name, const json& args) {
    try {
        if (name == "fx_press") return press(args);
        if (name == "fx_screen") return screen(args);
        if (name == "fx_status") return status();
        if (name == "fx_wait_idle") return wait_idle(args);
        if (name == "fx_reset") return reset(args);
        if (name == "fx_read_memory") return read_memory(args);
        if (name == "fx_snapshot") return snapshot(args);
        if (name == "fx_record") return record(args, recorder_, false);
        if (name == "fx_record_device") return record(args, device_recorder_, true);
        if (name == "fx_headless") return headless(args);
    } catch (const ToolError& e) {
        return fail(e.what());
    } catch (const Error& e) {
        return fail(e.what());
    }
    throw UnknownTool(name);
}

json FxTools::screen_content(int scale, bool ascii) {
    const auto vram = be_.read_memory(kVramAddr, kVramSize);
    const Lcd lcd = decode_vram(vram.data());
    json items = json::array();
    items.push_back({{"type", "image"}, {"data", base64(lcd_to_png(lcd, scale))}, {"mimeType", "image/png"}});
    std::string text = "Status icons: " + icons_text(lcd);
    if (ascii) text += "\n" + to_ascii(lcd, false);  // all 63 rows, so row numbers keep their meaning
    items.push_back(text_item(text));
    return items;
}

json FxTools::press(const json& args) {
    if (!args.contains("keys") || !args["keys"].is_array()) throw ToolError("keys must be an array of key names");
    const json& names = args["keys"];
    if (names.empty() || names.size() > size_t(kMaxKeys))
        throw ToolError("keys must have 1 to " + std::to_string(kMaxKeys) + " items");
    const int timeout = int_arg(args, "timeout_ms", 5000, 100, 60000);
    const bool want_screen = bool_arg(args, "screen", true);
    const int scale = int_arg(args, "scale", 3, 1, 8);

    // Resolve every name before pressing anything.
    std::vector<const KeyDef*> keys;
    std::string unknown;
    for (size_t i = 0; i < names.size(); ++i) {
        const json& n = names[i];
        // 5 (a number) would otherwise be reported as "unknown key 5", although "5" is a valid name.
        if (!n.is_string())
            throw ToolError("keys[" + std::to_string(i) + "] must be a string (got " + n.dump() + "), e.g. \"5\"");
        const KeyDef* k = find_key(n.get<std::string>());
        if (!k) unknown += (unknown.empty() ? "" : ", ") + n.get<std::string>();
        keys.push_back(k);
    }
    if (!unknown.empty()) throw ToolError("unknown key(s): " + unknown + ". Valid keys: " + key_names_list());

    // The whole sequence is one turn: another process's keys never land in the middle of it. A busy
    // calculator throws fx::Error, which call_tool returns as an isError result.
    EmulatorLock lock;
    const auto t0 = std::chrono::steady_clock::now();
    std::string pressed, recording_note;
    json pressed_names = json::array();  // the keys' own names (aliases resolved), for the dashboard
    for (size_t i = 0; i < keys.size(); ++i) {
        recorder_.note_key(caption_label(*keys[i]));  // caption for a running fx_record
        device_recorder_.note_key(caption_label(*keys[i]));
        try {
            // ON restarts the calculator instead of handing it a key: the exe writes no key code for
            // it (so be_.press reported "not accepted" although the restart happened), and the
            // restarted firmware ignores keys for ~3 s. Wait for it the way fx_reset does.
            if (keys[i] == find_key("ON")) {
                const std::string why = restart(std::max(timeout, 10000));
                if (!why.empty()) throw Error(why);
            } else {
                be_.press(*keys[i], timeout);
            }
        } catch (const Error& e) {
            recorder_.mark_result();  // the keys pressed so far stay one step (one key log row)
            device_recorder_.mark_result();
            throw ToolError("stopped at key " + std::to_string(i + 1) + " (" + keys[i]->name + "): " + e.what());
        }
        lock.touch();  // still active: the dashboard keeps showing the calculator as in use
        pressed += (pressed.empty() ? "" : " ") + std::string(keys[i]->name);
        pressed_names.push_back(keys[i]->name);
        // Keys can follow each other faster than the recorder polls: hand it the screen now.
        // A failed read only costs the recording this extra frame (its own polling goes on), so it is
        // reported in the result instead of stopping the key sequence.
        if (recorder_.capturing() || device_recorder_.capturing()) {
            try {
                const auto vram = be_.read_memory(kVramAddr, kVramSize);
                const uint8_t mode = capture::read_mode(be_);  // for the mode keys' captions
                recorder_.add_frame(vram, mode);
                device_recorder_.add_frame(vram, mode);
            } catch (const Error& e) {
                if (recording_note.empty())
                    recording_note = " Recording: the screen after key " + std::to_string(i + 1) + " (" +
                                     keys[i]->name + ") could not be read: " + e.what();
            }
        }
    }
    recorder_.mark_result();  // the screen the caller reads now: playback holds it result_hold_ms
    device_recorder_.mark_result();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    json content = json::array({text_item("Pressed " + std::to_string(keys.size()) + " key(s): " + pressed +
                                          " (" + std::to_string(ms) + " ms)" + recording_note)});
    if (want_screen)
        for (auto& item : screen_content(scale, false)) content.push_back(item);
    json r = ok(content);
    r["structuredContent"] = {{"keys", std::move(pressed_names)}};
    return r;
}

json FxTools::screen(const json& args) {
    return ok(screen_content(int_arg(args, "scale", 3, 1, 8), bool_arg(args, "ascii", false)));
}

json FxTools::status() {
    const Status s = be_.status();
    json j = {{"connected", s.connected}, {"backend", s.backend}, {"detail", s.detail}};
    if (s.connected) {
        static const char* kStates[] = {"run", "halt", "stop"};
        j["pid"] = s.pid;
        if (s.cpu_state >= 0 && s.cpu_state <= 2) j["cpu_state"] = kStates[s.cpu_state];  // direct only
        if (s.mailbox >= 0) j["mailbox"] = s.mailbox;
        j["idle"] = s.idle;
    }
    json r = ok({text_item(j.dump(2))});
    r["structuredContent"] = j;
    if (!s.connected) r["isError"] = true;
    return r;
}

json FxTools::wait_idle(const json& args) {
    const int timeout = int_arg(args, "timeout_ms", 5000, 0, 60000);
    if (!be_.wait_idle(timeout)) return fail("timeout: calculator still busy after " + std::to_string(timeout) + " ms");
    return ok({text_item("idle: waiting for a key")});
}

json FxTools::reset(const json& args) {
    const int timeout = int_arg(args, "timeout_ms", 10000, 500, 60000);
    EmulatorLock lock;  // ON and the wait for the restart are one turn (busy: fx::Error -> isError)
    const auto t0 = std::chrono::steady_clock::now();
    auto elapsed = [&] {
        return int(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
    };
    recorder_.note_key("ON");
    device_recorder_.note_key("ON");
    // However it ends, the reset is a step of its own in a recording (its own key log row), and the
    // screen it leaves is held like a result.
    // It is also the holder's last activity (the dashboard shows the calculator in use for a while).
    struct EndStep {
        FxTools& tools;
        EmulatorLock& lock;
        ~EndStep() {
            tools.recorder_.mark_result();
            tools.device_recorder_.mark_result();
            lock.touch();
        }
    } end_step{*this, lock};
    const std::string why = restart(timeout);
    if (!why.empty()) return fail(why);
    json content = json::array({text_item("reset done (" + std::to_string(elapsed()) + " ms)")});
    for (auto& item : screen_content(3, false)) content.push_back(item);
    return ok(content);
}

std::string FxTools::restart(int timeout) {
    const auto t0 = std::chrono::steady_clock::now();
    auto elapsed = [&] {
        return int(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
    };
    if (!be_.reset(timeout)) return "reset sent, but the calculator did not become idle in time";
    // A reset blanks the LCD at once and keeps it blank for ~3 s (measured: blank from the ON click,
    // idle again after ~0.8 s, first dots after ~3.1-3.3 s); keys are ignored until the input cursor
    // appears. So wait for the blank screen first, then for any dark dot. A dark screen right after
    // be_.reset() means the ON press has not taken effect yet: taking it as "ready" made fx_reset
    // return in ~0.5 s with the old screen, and the restart then blanked the next result.
    bool blank = false, ready = false;
    while (!ready && elapsed() < timeout) {
        const auto vram = be_.read_memory(kVramAddr, kVramSize);
        bool dark = false;
        for (size_t i = 32; i < kVramSize && !dark; ++i) dark = vram[i] != 0;  // rows 1..63
        if (!blank) blank = !dark;
        else ready = dark;
        if (!ready) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    if (!blank) return "ON was pressed, but the calculator did not restart (the screen never went blank)";
    if (!ready) return "reset done, but the screen stayed blank (calculator not ready yet)";
    if (!be_.wait_idle(std::max(0, timeout - elapsed())))
        return "reset done, but the calculator did not become idle in time";
    return "";
}

json FxTools::read_memory(const json& args) {
    const uint32_t addr = address_arg(args);
    const int n = int_arg(args, "length", 16, 1, kMaxRead);
    if (!memory_range_allowed(addr, uint32_t(n)))
        throw ToolError("range not allowed; use 0xD000-0xFFFF or 0x48E00-0x4B7FF");
    const auto bytes = be_.read_memory(addr, uint32_t(n));
    std::string out;
    char buf[16];
    for (int i = 0; i < n; i += 16) {
        std::snprintf(buf, sizeof(buf), "%05X:", addr + i);
        out += buf;
        for (int j = i; j < std::min(n, i + 16); ++j) {
            std::snprintf(buf, sizeof(buf), " %02X", bytes[j]);
            out += buf;
        }
        out += '\n';
    }
    return ok({text_item(out)});
}

json FxTools::snapshot(const json& args) {
    const std::string path = string_arg(args, "path");
    capture::RenderOptions ro;
    ro.scale = int_arg(args, "scale", 4, 1, 8);
    ro.icons = bool_arg(args, "icons", true);
    ro.art = capture::emulator_art();  // built-in status icons (always available)
    const bool inline_image = bool_arg(args, "image", false);
    std::filesystem::path file;
    try {
        file = capture::output_base(path, "snap", {".png"});
    } catch (const Error& e) {
        throw ToolError(e.what());
    }
    file += ".png";
    const auto vram = be_.read_memory(kVramAddr, kVramSize);
    const capture::Image img = capture::render_frame(vram.data(), ro);
    const std::vector<uint8_t> png = capture::image_to_png(img);
    try {
        capture::write_new_file(file, png);
    } catch (const Error& e) {
        throw ToolError(e.what());
    }
    const std::string where = capture::utf8(file);
    json content = json::array({text_item("saved " + where + " (" + std::to_string(img.w) + "x" +
                                          std::to_string(img.h) + " px, " + std::to_string(png.size()) + " bytes)")});
    if (inline_image) content.push_back({{"type", "image"}, {"data", base64(png)}, {"mimeType", "image/png"}});
    json r = ok(content);
    r["structuredContent"] = {{"path", where}, {"width", img.w}, {"height", img.h}, {"bytes", png.size()}};
    return r;
}

json FxTools::headless(const json& args) {
    const std::string action = string_arg(args, "action");
    WindowState w;
    if (action == "hide" || action == "show") {
        EmulatorLock lock;  // never moves the window in the middle of another process's keys
        w = action == "hide" ? be_.hide_window() : be_.show_window();
    } else if (action == "status") {
        w = be_.window_state();
    } else {
        throw ToolError("action must be \"hide\", \"show\" or \"status\"");
    }
    json j = {{"hidden", !w.on_screen},
              {"on_screen", w.on_screen},
              {"minimized", w.minimized},
              {"headless", w.headless},
              {"hidden_by_server", w.hidden_by_server},
              {"launched_by_server", w.launched_by_server},
              {"rect", {{"left", w.left}, {"top", w.top}, {"width", w.width}, {"height", w.height}}}};
    if (action != "status") j["changed"] = w.changed;
    std::string text;
    if (action == "hide") text = w.changed ? "emulator window moved off-screen" : "emulator window was already off-screen";
    else if (action == "show") text = w.changed ? "emulator window shown again" : "emulator window was already on screen";
    else text = w.on_screen ? "emulator window is on screen" : w.minimized ? "emulator window is minimized"
                                                                           : "emulator window is off-screen";
    json r = ok({text_item(text + "\n" + j.dump(2))});
    r["structuredContent"] = j;
    return r;
}

json FxTools::record(const json& args, capture::Recorder& rec, bool device) {
    const std::string tool = device ? "fx_record_device" : "fx_record";
    const std::string action = string_arg(args, "action");
    if (action == "status") {
        const auto i = rec.info();
        json j = {{"recording", i.active}, {"capturing", i.capturing}};
        if (i.active) {
            j["seconds"] = std::round(i.seconds * 10) / 10;
            j["frames"] = i.frames;
            j["keys"] = i.keys;
            j["path"] = i.base;
        }
        if (!i.note.empty()) j["note"] = i.note;
        json r = ok({text_item(j.dump(2))});
        r["structuredContent"] = j;
        return r;
    }
    if (action == "stop") {
        capture::OutputResult res;
        try {
            res = rec.stop();
        } catch (const Error& e) {
            throw ToolError(e.what());
        }
        json files = json::array();
        std::string text = "recording stopped after " + std::to_string(int(std::round(res.seconds))) + " s, " +
                           std::to_string(res.images) + " distinct screens, " + std::to_string(res.keys) + " keys";
        for (const auto& f : res.files) {
            files.push_back(capture::utf8(f));
            text += "\nsaved " + capture::utf8(f);
        }
        if (res.video_seconds > 0) {
            char len[48];
            std::snprintf(len, sizeof len, "\nvideo length %.1f s", res.video_seconds);
            text += len;
        }
        for (const auto& n : res.notes) text += "\nnote: " + n;
        for (const auto& e : res.errors) text += "\nerror: " + e;
        json r = ok({text_item(text)});
        r["structuredContent"] = {{"files", files}, {"images", res.images}, {"seconds", res.seconds},
                                  {"keys", res.keys}, {"errors", res.errors}, {"notes", res.notes},
                                  {"video_seconds", std::round(res.video_seconds * 10) / 10}};
        if (res.files.empty()) r["isError"] = true;
        return r;
    }
    if (action != "start") throw ToolError("action must be \"start\", \"stop\" or \"status\"");

    capture::StartOptions so;
    std::string why;
    so.out.render.art = capture::emulator_art(&why);
    if (device) {
        if (!so.out.render.art) throw ToolError("the whole-calculator view could not load the built-in calculator face: " + why);
        so.out.device = true;
    } else {
        so.out.render.scale = int_arg(args, "scale", 3, 1, 8);
        so.out.render.icons = bool_arg(args, "icons", true);
    }
    so.out.render.captions = bool_arg(args, "captions", true);
    so.out.fps = int_arg(args, "fps", 30, 1, 60);
    so.out.key_hold_ms = int_arg(args, "key_hold_ms", 350, 0, 5000);
    so.out.result_hold_ms = int_arg(args, "result_hold_ms", 1500, 0, 10000);
    so.max_seconds = int_arg(args, "max_seconds", 600, 1, 3600);
    const bool have_ffmpeg = !capture::find_ffmpeg().empty();
    if (args.contains("formats")) {
        const json& f = args["formats"];
        const char* kFormats = "formats must be a list of \"gif\", \"mp4\" and/or \"png\"";
        if (!f.is_array() || f.empty() || f.size() > 3) throw ToolError(kFormats);
        so.out.gif = so.out.mp4 = false;
        for (const auto& x : f) {
            if (x == "gif") so.out.gif = true;
            else if (x == "mp4") so.out.mp4 = true;
            else if (x == "png" || x == "jpg") so.out.jpg = true;
            else throw ToolError(kFormats);
        }
        if (so.out.mp4 && !have_ffmpeg)
            throw ToolError("mp4 needs ffmpeg, which was not found: set FX_FFMPEG to ffmpeg.exe or put it on PATH");
    } else {
        so.out.gif = true;
        so.out.mp4 = have_ffmpeg;
    }
    so.out.title = string_arg(args, "title");
    so.out.title_label = keylog_label(config_);
    if (std::count_if(so.out.title.begin(), so.out.title.end(), [](char c) { return (c & 0xC0) != 0x80; }) > kMaxTitle)
        throw ToolError("title is too long (at most " + std::to_string(kMaxTitle) + " characters)");
    std::vector<std::string> exts;
    if (so.out.gif) exts.push_back(".gif");
    if (so.out.mp4) exts.push_back(".mp4");
    if (so.out.jpg) exts.push_back(".png");
    try {
        so.out.base = capture::output_base(string_arg(args, "path"), device ? "fxMation-device" : "fxMation", exts);
        rec.start(so);
    } catch (const Error& e) {
        throw ToolError(e.what());
    }
    std::string files;
    for (const auto& e : exts) files += (files.empty() ? "" : ", ") + capture::utf8(so.out.base) + e;
    return ok({text_item("recording started: " + files + " (stops capturing by itself after " +
                         std::to_string(so.max_seconds) + " s). Call " + tool + " with action \"stop\" to save.")});
}

json FxTools::list_resources() {
    json out = json::array({
        {{"uri", "fxmation://spec"}, {"name", "spec"}, {"title", "How to drive the fx-580VN X"},
         {"mimeType", "text/markdown"}},
        {{"uri", "fxmation://keys"}, {"name", "keys"}, {"title", "Key table (name, KI, KO, rect)"},
         {"mimeType", "application/json"}},
        {{"uri", "fxmation://config"}, {"name", "config"},
         {"title", "User settings (config/fx-settings.json): calculator setup, languages, variables, captures folder"},
         {"mimeType", "application/json"}},
    });
    for (const auto& g : list_guides(guide_dir_))
        out.push_back({{"uri", g.uri}, {"name", g.name}, {"title", g.title}, {"mimeType", "text/markdown"}});
    return out;
}

std::optional<json> FxTools::read_resource(const std::string& uri) {
    if (uri == "fxmation://spec")
        return json{{"contents", {{{"uri", uri}, {"mimeType", "text/markdown"}, {"text", kSpec}}}}};
    if (uri == "fxmation://keys") {
        json arr = json::array();
        for (const auto& k : all_keys())
            arr.push_back({{"name", k.name}, {"ki", k.ki}, {"ko", k.ko}, {"rect", {k.x, k.y, k.w, k.h}}});
        return json{{"contents", {{{"uri", uri}, {"mimeType", "application/json"}, {"text", arr.dump()}}}}};
    }
    if (uri == "fxmation://config") {
        json report = config_report(config_);
        report["captures_dir"] = capture::utf8(capture::captures_dir());  // where files really go
        return json{{"contents", {{{"uri", uri}, {"mimeType", "application/json"}, {"text", report.dump(2)}}}}};
    }
    if (auto text = read_guide(guide_dir_, uri))
        return json{{"contents", {{{"uri", uri}, {"mimeType", "text/markdown"}, {"text", *text}}}}};
    return std::nullopt;
}

}  // namespace fx
