"""Writes firmware/core/magnetic.h: how far compass north is from true north across the continental US, and how steeply the field dips.
Source: World Magnetic Model 2025 (NOAA/BGS, public domain), through pygeomag. Rerun with a new model after 2029."""
import pathlib
from pygeomag import GeoMag
g = GeoMag(coefficients_file="wmm/WMM_2025.COF"); YEAR = 2028.0; LA, LO, S = (24, 50), (-126, -66), 2
rows = [[g.calculate(glat=a, glon=o, alt=0.2, time=YEAR) for o in range(LO[0], LO[1] + 1, S)] for a in range(LA[0], LA[1] + 1, S)]
def tab(name, f): return f"static const int16_t {name}[{len(rows)}][{len(rows[0])}] = {{\n" + ",\n".join("  {" + ", ".join(str(round(f(c) * 10)) for c in r) + "}" for r in rows) + "};\n"
out = f"""// Made by card-tools/make_magnetic.py from the World Magnetic Model 2025, for {YEAR:.0f}. Tenths of a degree. Do not edit by hand.
#pragma once
#include <algorithm>
#include <cstdint>
namespace nomad {{
{tab("MAG_DECL", lambda c: c.d)}{tab("MAG_DIP", lambda c: c.i)}
inline float magAt(const int16_t t[{len(rows)}][{len(rows[0])}], double lat, double lon) {{   // straight-line blend between grid points {S} degrees apart
  double y = std::clamp((lat - {LA[0]}) / {S}, 0.0, {len(rows)-1} - 1e-6), x = std::clamp((lon - {LO[0]}) / {S}, 0.0, {len(rows[0])-1} - 1e-6); int j = int(y), i = int(x); double v = y - j, u = x - i;
  return float(((t[j][i] * (1 - u) + t[j][i + 1] * u) * (1 - v) + (t[j + 1][i] * (1 - u) + t[j + 1][i + 1] * u) * v) / 10);
}}
inline float declination(double lat, double lon) {{ return magAt(MAG_DECL, lat, lon); }}   // degrees to add to a compass heading
inline float dipAngle(double lat, double lon) {{ return magAt(MAG_DIP, lat, lon); }}        // degrees the field points below level
}}
"""
pathlib.Path(__file__).resolve().parent.parent.joinpath("firmware/core/magnetic.h").write_text(out)
