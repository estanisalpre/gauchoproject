"""Genera truck_blob.h: piezas de un Scania R y de un acoplado del juego base, en el formato que espera el motor
(texto SII comprimido con zlib). Sólo contiene rutas a archivos que cada jugador ya tiene."""
import pathlib, zlib
T = "/def/vehicle/truck/scania.r_2016/"
plain = ["data", "chassis/4x2", "cabin/normal", "interior/cab_r_norm_black_dark", "engine/dc13_370",
         "transmission/grs905", "head_light/standard"]
wheels = ["f_tire/1", "f_disc/front_disc_02_matt_gray", "f_hub/front_hub_01", "f_nuts/front_nuts_01_steel",
          "r_tire/1", "r_disc/rear_disc_01_matt_gray", "r_hub/rear_hub_01", "r_nuts/rear_nuts_01_steel"]
addons = ["badge/r370"] + ["accessory/" + a for a in (
    "doorhndl/stock_blk", "doorstep/shape1", "f_badge/stock", "f_bumper/mid_nofog", "f_fender/stock_blk",
    "f_inlay_cab/stock", "f_inlay_chs/stock", "f_intake_cab/spacegray", "f_intake_chs/spacegray",
    "f_intk_b_cab/lightgray", "f_intk_b_chs/lightgray", "f_light_chs/shape2_blk", "f_light_mid/intake",
    "f_light_top/nrm_covered", "f_logo/stock", "f_mirror/stock", "f_wnd_frame/stock",
    "mirror/stock", "r_bumper/stock_blk", "r_chs_cover/stock_4x2", "r_fender/4x2_blk", "r_mudflap/shape1",
    "s_mirror/stock", "s_panel/stock", "sideskirt/long_cover", "steering_w/standard", "trlr_cables/stock")]
units = [("vehicle_accessory", T + p, "") for p in plain]
units += [("vehicle_paint_job_accessory", T + "paint_job/color0", "")]
units += [("vehicle_wheel_accessory", "/def/vehicle/" + w, " offset: 0\n") for w in wheels]
units += [("vehicle_addon_accessory", T + a, "") for a in addons]
# Acoplado "scs.box.single_2.curtain": semirremolque de lona de dos ejes.
B = "/def/vehicle/trailer_owned/scs.box/"
W = "/def/vehicle/trailer_wheel/"
trailer = [("vehicle_accessory", B + p, "") for p in ("data", "chassis/ch_2", "body/curtain_136")]
trailer += [("vehicle_paint_job_accessory", B + "paint_job/color", "")]
trailer += [("vehicle_addon_accessory", B + "accessory/" + a, "") for a in (
    "r_bumper/euro_3", "chs_f_l/cage_136", "chs_f_r/cage_136", "markers/simple_c")]
trailer += [("vehicle_wheel_accessory", W + w, f" offset: {axle}\n") for axle in (2, 0) for w in (
    "r_tire/385_55_r22_t", "r_disc/disc_0_01_matt_gray", "r_hub/hub_0_01", "r_nuts/nuts_steel_0_01")]


def blob(name, units):
    text = "SiiNunit\n{\n" + "".join(
        f'{kind} : _nameless.6a0.{i:04x} {{\n{extra} data_path: "{path}.sii"\n}}\n\n'
        for i, (kind, path, extra) in enumerate(units)) + "}\n"
    assert len(text) < 0x8000
    data = zlib.compress(text.encode(), 9)
    print(name, len(units), "piezas,", len(text), "->", len(data), "bytes")
    rows = "\n".join("    " + ", ".join(map(str, data[i:i + 20])) + "," for i in range(0, len(data), 20))
    return f"inline constexpr uint8_t {name}[] = {{\n{rows}\n}};\n"


out = pathlib.Path(__file__).with_name("truck_blob.h")
out.write_text("// Generado por make_truck.py. No editar.\n#pragma once\n#include <cstdint>\n" +
               blob("kTruckBlob", units) + blob("kTrailerBlob", trailer))
