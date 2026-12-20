"""Remove per-byte division from pngle 1.0.2 without changing installed files."""

import hashlib
from pathlib import Path
import sys


PNGLE_SHA256 = "37f95b404b394ff65ddd132edb07b6a46f5dee5c9142e7c82ae1c83032c3d5fa"


def generate(original: Path, output: Path):
    source = original.read_text(encoding="utf-8")
    if hashlib.sha256(source.encode()).hexdigest() != PNGLE_SHA256:
        raise RuntimeError("Review scanline arithmetic before changing pngle 1.0.2")

    # The ring holds a scanline and two pixels. Each step crosses at most one boundary.
    size = "pngle->scanline_ringbuf_size"
    cursor = "pngle->scanline_ringbuf_cidx"
    for index in (cursor, "*ridx"):
        source = source.replace(f"({index} + 1) % {size}", f"{index} + 1 == {size} ? 0 : {index} + 1")
    start = source.index("size_t bidx =")
    end = source.index("size_t aidx =", start)
    source = source[:start] + f"""size_t bidx = cidx + bytes_per_pixel;
		if (bidx >= {size}) bidx -= {size};
		""" + source[end:]
    source = source.replace(f"({cursor} + {size} - bytes_per_pixel) % {size}",
                            f"({cursor} < bytes_per_pixel ? {cursor} + {size} : {cursor}) - bytes_per_pixel")

    source = source.replace("pngle->hdr.depth == 16 ? 1 :", "pngle->hdr.depth >= 8 ? 1 :")
    start = source.index("uint8_t rgba[4] = {")
    end = source.index("};", start) + 2
    source = source[:start] + """uint8_t rgba[4];
			if (maxval == 255) {
				for (int i = 0; i < 4; i++) rgba[i] = v[i];
			} else {
				for (int i = 0; i < 4; i++) rgba[i] = (v[i] * 255 + maxval / 2) / maxval;
			}""" + source[end:]
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text(encoding="utf-8") != source:
        output.write_text(source, encoding="utf-8")


def replace_decoder(target, source, env):
    original = Path(source[0].srcnode().get_abspath())
    if not original.match("*/pngle/src/pngle.c"):
        return target, source
    output = Path(env.subst("$BUILD_DIR")) / "patched-pngle/pngle.c"
    generate(original, output)
    env.AppendUnique(CPPPATH=[str(original.parent)])
    return target, [env.File(str(output))]


def install_emitter(env, node):
    from SCons.Builder import ListEmitter

    builder = env["BUILDERS"]["StaticObject"]
    emitter = builder.emitter[".c"]
    if not isinstance(emitter, ListEmitter) or replace_decoder not in emitter:
        builder.add_emitter(".c", ListEmitter([emitter, replace_decoder]))
    return node


if "Import" in globals():
    Import("env")  # noqa: F821
    env.AddBuildMiddleware(install_emitter, "*/pngle/src/pngle.c")  # noqa: F821
elif __name__ == "__main__":
    generate(Path(sys.argv[1]), Path(sys.argv[2]))
