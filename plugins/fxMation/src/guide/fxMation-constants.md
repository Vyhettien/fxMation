# fx-580VN X: scientific constants (CONST) and unit conversions (CONV)

47 built-in physical constants (`SHIFT 7`, CODATA 2014) and 40 unit conversions (`SHIFT 8`). Every value
and key path below was run on the Emulator (Math input, Norm 1) on 2026-12-18 unless marked *(manual)*.

## 1. How the menus work

- `SHIFT 7` opens the CONST groups: page 1 `1` Universal, `2` Electromagnetic, `3` Atomic&Nuclear,
  `4` Physico-Chem; `Down` gives page 2: `1` Adopted Values, `2` Other.
- A group opens as **one screen** listing all its items in a grid (no paging). Items 1–9 are digits;
  items 10–17 are labelled `A B C D E F M x` and chosen with the keys `(-)` `''"` `x^-1` `sin` `cos`
  `tan` `M+` `x` (no `ALPHA`).
- Choosing a constant types its symbol (h, c₀, e…) into the expression; it acts like π: implied
  multiplication works (`2 SHIFT 7 1 3 =` → 599584916) and binds tighter than ÷ (`h ÷ 2e` is shown and
  computed as h÷(2e)).
- `SHIFT 8` opens CONV the same way: page 1 `1` Length, `2` Area, `3` Volume, `4` Mass; `Down`: `1`
  Velocity, `2` Pressure, `3` Energy, `4` Power; `Down Down`: `1` Temperature. Type the value first,
  then the conversion: `5 SHIFT 8 1 2 =` → 5 cm▶in = 250/127.
- CONV right after a result inserts `Ans` (`5 =`, `SHIFT 8 1 2 =` → Ans cm▶in = 250/127).
- Exact factors are shown as fractions in Math output; `t` (273.15) is shown as 5463/20. For a decimal
  use `SHIFT =`: `S<>D` on 250/127 gives the recurring form 1.‹968503937…› (Recurring Dec On), not a
  rounded decimal.
- Where they work (run): CONST in Calculate, Table f(x), Equation coefficients and CALC expressions
  (`h c₀ ÷ x`, CALC 5×10⁻⁷ → 3.972891648×10⁻¹⁹); CONV in Calculate and Complex. **Not in Base-N**: `SHIFT 7`
  and `SHIFT 8` insert nothing.

## 2. Constants (`SHIFT 7`)

| Keys | Symbol | Name | Value (screen) | Unit |
|---|---|---|---|---|
| `SHIFT 7 1 1` | h | Planck constant | 6.62607004×10⁻³⁴ | J·s |
| `SHIFT 7 1 2` | ħ | reduced Planck constant | 1.0545718×10⁻³⁴ | J·s |
| `SHIFT 7 1 3` | c₀ | speed of light in vacuum | 299792458 | m/s |
| `SHIFT 7 1 4` | ε₀ | electric constant | 8.854187817×10⁻¹² | F/m |
| `SHIFT 7 1 5` | μ₀ | magnetic constant | 1.256637061×10⁻⁶ | N/A² |
| `SHIFT 7 1 6` | Z₀ | impedance of vacuum | 376.7303135 | Ω |
| `SHIFT 7 1 7` | G | gravitational constant | 6.67408×10⁻¹¹ | m³/(kg·s²) |
| `SHIFT 7 1 8` | l_P | Planck length | 1.616229×10⁻³⁵ | m |
| `SHIFT 7 1 9` | t_P | Planck time | 5.39116×10⁻⁴⁴ | s |
| `SHIFT 7 2 1` | μ_N | nuclear magneton | 5.050783699×10⁻²⁷ | J/T |
| `SHIFT 7 2 2` | μ_B | Bohr magneton | 9.274009994×10⁻²⁴ | J/T |
| `SHIFT 7 2 3` | e | elementary charge | 1.602176621×10⁻¹⁹ | C |
| `SHIFT 7 2 4` | Φ₀ | magnetic flux quantum | 2.067833831×10⁻¹⁵ | Wb |
| `SHIFT 7 2 5` | G₀ | conductance quantum | 7.748091731×10⁻⁵ | S |
| `SHIFT 7 2 6` | K_J | Josephson constant | 4.835978525×10¹⁴ | Hz/V |
| `SHIFT 7 2 7` | R_K | von Klitzing constant | 25812.80746 | Ω |
| `SHIFT 7 3 1` | m_p | proton mass | 1.672621898×10⁻²⁷ | kg |
| `SHIFT 7 3 2` | m_n | neutron mass | 1.674927471×10⁻²⁷ | kg |
| `SHIFT 7 3 3` | m_e | electron mass | 9.10938356×10⁻³¹ | kg |
| `SHIFT 7 3 4` | m_μ | muon mass | 1.883531594×10⁻²⁸ | kg |
| `SHIFT 7 3 5` | a₀ | Bohr radius | 5.291772107×10⁻¹¹ | m |
| `SHIFT 7 3 6` | α | fine-structure constant | 7.297352566×10⁻³ | – |
| `SHIFT 7 3 7` | r_e | classical electron radius | 2.817940323×10⁻¹⁵ | m |
| `SHIFT 7 3 8` | λ_C | Compton wavelength | 2.426310237×10⁻¹² | m |
| `SHIFT 7 3 9` | γ_p | proton gyromagnetic ratio | 267522190 | 1/(s·T) |
| `SHIFT 7 3 (-)` | λ_C,p | proton Compton wavelength | 1.321409854×10⁻¹⁵ | m |
| `SHIFT 7 3 ''"` | λ_C,n | neutron Compton wavelength | 1.319590905×10⁻¹⁵ | m |
| `SHIFT 7 3 x^-1` | R∞ | Rydberg constant | 10973731.57 | 1/m |
| `SHIFT 7 3 sin` | μ_p | proton magnetic moment | 1.410606787×10⁻²⁶ | J/T |
| `SHIFT 7 3 cos` | μ_e | electron magnetic moment | −9.28476462×10⁻²⁴ | J/T |
| `SHIFT 7 3 tan` | μ_n | neutron magnetic moment | −9.662365×10⁻²⁷ | J/T |
| `SHIFT 7 3 M+` | μ_μ | muon magnetic moment | −4.49044826×10⁻²⁶ | J/T |
| `SHIFT 7 3 x` | m_τ | tau mass | 3.16747×10⁻²⁷ | kg |
| `SHIFT 7 4 1` | u | atomic mass unit | 1.66053904×10⁻²⁷ | kg |
| `SHIFT 7 4 2` | F | Faraday constant | 96485.33289 | C/mol |
| `SHIFT 7 4 3` | N_A | Avogadro constant | 6.022140857×10²³ | 1/mol |
| `SHIFT 7 4 4` | k | Boltzmann constant | 1.38064852×10⁻²³ | J/K |
| `SHIFT 7 4 5` | V_m | molar volume, 273.15 K, 100 kPa | 0.022710947 | m³/mol |
| `SHIFT 7 4 6` | R | molar gas constant | 8.3144598 | J/(mol·K) |
| `SHIFT 7 4 7` | c₁ | first radiation constant | 3.74177179×10⁻¹⁶ | W·m² |
| `SHIFT 7 4 8` | c₂ | second radiation constant | 0.0143877736 | m·K |
| `SHIFT 7 4 9` | σ | Stefan–Boltzmann constant | 5.670367×10⁻⁸ | W/(m²·K⁴) |
| `SHIFT 7 Down 1 1` | g | standard gravity | 9.80665 | m/s² |
| `SHIFT 7 Down 1 2` | atm | standard atmosphere | 101325 | Pa |
| `SHIFT 7 Down 1 3` | R_K-90 | conventional von Klitzing constant | 25812.807 | Ω |
| `SHIFT 7 Down 1 4` | K_J-90 | conventional Josephson constant | 4.835979×10¹⁴ | Hz/V |
| `SHIFT 7 Down 2 1` | t | Celsius temperature offset | 5463/20 = 273.15 | K |

Units are the SI units of each constant (the screen shows none).

## 3. Conversions (`SHIFT 8`), value first

| Keys | Conversion | Result for 1 (screen) |
|---|---|---|
| `SHIFT 8 1 1` / `1 2` | in▶cm / cm▶in | 127/50 / 50/127 |
| `SHIFT 8 1 3` / `1 4` | ft▶m / m▶ft | 381/1250 / 1250/381 |
| `SHIFT 8 1 5` / `1 6` | yd▶m / m▶yd | 1143/1250 / 1250/1143 |
| `SHIFT 8 1 7` / `1 8` | mile▶km / km▶mile | 1.609344 / 0.6213711922 |
| `SHIFT 8 1 9` / `1 (-)` | n mile▶m / m▶n mile | 1852 / 1/1852 |
| `SHIFT 8 1 ''"` / `1 x^-1` | pc▶km / km▶pc | 3.085678×10¹³ / 3.24077885×10⁻¹⁴ |
| `SHIFT 8 2 1` / `2 2` | acre▶m² / m²▶acre | 4046.856 / 125/505857 |
| `SHIFT 8 3 1` / `3 2` | gal(US)▶L / L▶gal(US) | 3.785412 / 0.2641720373 |
| `SHIFT 8 3 3` / `3 4` | gal(UK)▶L / L▶gal(UK) | 4.54609 / 0.2199692483 |
| `SHIFT 8 4 1` / `4 2` | oz▶g / g▶oz | 28.34952 / 0.03527396584 |
| `SHIFT 8 4 3` / `4 4` | lb▶kg / kg▶lb | 0.4535924 / 2.204622476 |
| `SHIFT 8 Down 1 1` / `1 2` | km/h▶m/s / m/s▶km/h | 5/18 / 18/5 |
| `SHIFT 8 Down 2 1` / `2 2` | atm▶Pa / Pa▶atm | 101325 / 1/101325 |
| `SHIFT 8 Down 2 3` / `2 4` | mmHg▶Pa / Pa▶mmHg | 133.3224 / 7.50061505×10⁻³ |
| `SHIFT 8 Down 2 5` / `2 6` | kgf/cm²▶Pa / Pa▶kgf/cm² | 196133/2 / 2/196133 |
| `SHIFT 8 Down 2 7` / `2 8` | lbf/in²▶kPa / kPa▶lbf/in² | 6.894757 / 0.1450377439 |
| `SHIFT 8 Down 3 1` / `3 2` | kgf·m▶J / J▶kgf·m | 9.80665 / 0.1019716213 |
| `SHIFT 8 Down 3 3` / `3 4` | J▶cal / cal▶J | 5000/20929 / 20929/5000 (cal = 4.1858 J, 15 °C calorie) |
| `SHIFT 8 Down 4 1` / `4 2` | hp▶kW / kW▶hp | 7457/10000 / 1.341021859 |
| `SHIFT 8 Down Down 1 1` | °F▶°C | 0 → −160/9, 100 → 340/9 |
| `SHIFT 8 Down Down 1 2` | °C▶°F | 0 → 32, 100 → 212 |

Not in the menu: K (add `t`), eV (× e), kWh (× 3.6×10⁶), bar (× 10⁵ Pa), L↔m³ (× 10⁻³), atm↔mmHg (chain
two items, below).

## 4. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| Photon energy in eV for λ = 0.5 μm (E = hc/λ) | `AC SHIFT 7 1 1 SHIFT 7 1 3 / ( 0 . 5 OPTN 3 2 ) / SHIFT 7 2 3 =` | 2.479683948 |
| Same with the exam's h = 6.625×10⁻³⁴, c = 3×10⁸, e = 1.6×10⁻¹⁹ | `AC 6 . 6 2 5 *10^x (-) 3 4 * 3 *10^x 8 / ( 0 . 5 *10^x (-) 6 ) / 1 . 6 *10^x (-) 1 9 =` | 159/64 (= 2.484375) |
| 1 u·c² in MeV | `AC SHIFT 7 4 1 SHIFT 7 1 3 x^2 / SHIFT 7 2 3 / 1 *10^x 6 =` | 931.4940952 (exams use 931.5) |
| E = hc/x for several λ | `AC SHIFT 7 1 1 SHIFT 7 1 3 / x CALC 5 *10^x (-) 7 = =` | 3.972891648×10⁻¹⁹ |
| 25 °C in kelvin | `AC 2 5 + SHIFT 7 Down 2 1 =` | 5963/20 (= 298.15) |
| n = pV/(RT): 1 atm, 22.4 L, 0 °C | `AC SHIFT 7 Down 1 2 * 2 2 . 4 *10^x (-) 3 / ( SHIFT 7 4 6 * SHIFT 7 Down 2 1 ) =` | 0.999377087 |
| Solve x² = g (CONST in Equation coefficients) | `MENU 9 2 2 1 = 0 = (-) SHIFT 7 Down 1 1 = =` | x₁ = 3.131557121 |
| 760 mmHg in atm (no direct item: chain) | `AC 7 6 0 SHIFT 8 Down 2 3 SHIFT 8 Down 2 2 =` | 1.000000237 |
| 100 ft² in m² (chain a length twice) | `AC 1 0 0 SHIFT 8 1 3 SHIFT 8 1 3 =` | 9.290304 |
| −31 °C in °F | `AC (-) 3 1 SHIFT 8 Down Down 1 2 = SHIFT =` (`SHIFT =` gives the decimal) | −23.8 |

## 5. Hard problems and what to do

1. **The exam gives rounded constants** ("Cho h = 6,625.10⁻³⁴; c = 3.10⁸; 1u = 931,5 MeV/c²; R = 8,31;
   N_A = 6,02.10²³; T = t + 273; g = 9,8 or 10"). Type the given numbers (or `STO` them in A–F), not
   CONST: CONST differs by up to about 0.2 % (hc/e: 0.19 %), enough to change a Part III numeric answer. Use CONST
   only when no value is given, or to check.
2. **e (charge) vs e (Euler).** `SHIFT 7 2 3` is 1.602…×10⁻¹⁹; `ALPHA *10^x` is 2.718…: they look alike on
   screen. A result off by ~10¹⁹ means the wrong one.
3. **Order of operations.** Implied multiplication binds tighter than ÷: `h ÷ 2e` is h÷(2e). For a
   fraction use the Math `d/c` template. A conversion applies to the number right before it:
   `1 / 2 SHIFT 8 1 2` is 1 ÷ (2 cm▶in) = 127/100; bracket the value: `( 1 / 2 ) SHIFT 8 1 2` → 25/127.
4. **Minus sign before a temperature.** `(-) 3 1 °C▶°F` converts −31 (→ −23.8), but `0 - 3 1 °C▶°F`
   converts +31 and subtracts (→ −439/5 = −87.8).
5. **Squared and cubed units.** `2 in▶cm x^2` is (2 in in cm)² = 16129/625: the square of a converted
   length, not "2 in²". For areas chain the item twice (`100 ft▶m ft▶m`), for volumes three times.
6. **Temperature differences.** A change of 10 °C is 18 °F (× 9/5) and 10 K; `10 °C▶°F` gives 50 (it
   adds 32). Never convert a ΔT with the menu.
7. **Molar volume.** CONST V_m = 22.71 L/mol is for 0 °C and 1 bar: neither 22.4 (old đktc) nor 24.79
   (đkc, 25 °C, 1 bar). Use the number the problem states.
8. **Units are SI.** Masses in kg (u = 1.66×10⁻²⁷ kg), energies in J: divide by e for eV, by 10⁶·e for MeV.
   Atomic masses in u: m_p ÷ u = 1.007276467, m_n ÷ u = 1.008664916.
9. **Blog key codes from older models are wrong here.** fx-570ES/570VN PLUS guides type `SHIFT 7` plus a
   two-digit code (`SHIFT 7 2 8` = c₀ there); on the fx-580VN X `SHIFT 7 2 8` does not exist: use the
   group and item above.
10. **Rounded factors.** acre, gal(US), ounce, pound, mmHg, psi and hp are rounded, so round trips and
    chains can be off in the 7th–10th digit (760 mmHg = 1.000000237 atm). cal is the 15 °C calorie
    (4.1858 J): a textbook with 4.18 or 4.2 J gives a slightly different answer.

## Sources

[manual: scientific constants](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/scientific_constants.html),
[manual: metric conversion](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/metric_conversion.html)
(its m▶ft row prints "[m]" and its L▶gal(US) decimal has an extra digit: both typos),
[manual: calculation priority](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/technical_informatoin/sequence.html),
[NIST SP 811 appendix B.9](https://www.nist.gov/pml/special-publication-811/nist-guide-si-appendix-b-conversion-factors/nist-guide-si-appendix-b9) (conversion factors),
[đề thi thử 2025 THPT Nam Trực](https://chuvanbien.vn/upload_images/files/File_de_truong_so/LOP12_DETHITHUTOTNGHIEPTHPT-LAN2_NAMTRUC.pdf)
(given constants R = 8,31, N_A = 6,02.10²³, T = t + 273),
[fx-570VN PLUS manual: constants](https://support.casio.com/global/vi/calc/manual/fx-570VNPLUS_vi/function_calculations/scientific_constants.html) (the older two-digit codes),
[HOCMAI: 2025 physics question with two accepted answers](https://huongnghiep.hocmai.vn/tot-nghiep-thpt-2025-cau-hoi-vat-ly-dau-tien-trong-lich-su-thi-thpt-co-2-dap-an-deu-dung-bo-gd%e2%80%91dt-khang-dinh-tao-su-cong-bang),
[meta.vn: đổi đơn vị](https://meta.vn/hotro/cach-doi-don-vi-tren-may-tinh-casio-fx-580vnx-18797) (right paths, small errors).
