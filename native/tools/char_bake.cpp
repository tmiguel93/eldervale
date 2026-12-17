// eldervale_char_bake: .glb (LOD0 + opcional LOD1) -> esqueleto/clipes ozz + malhas .evmesh (LOD0/1/2) + manifest.json.
// Uso: eldervale_char_bake <lod0.glb> <lod1.glb|-> <pasta_saida> [--lod2-ratio R] [--lod2-error E]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "charpipe/char_bake.h"

int main(int argc, char** argv) {
    if (argc < 4) { std::fprintf(stderr, "uso: %s <lod0.glb> <lod1.glb|-> <saida> [--lod2-ratio R] [--lod2-error E]\n", argv[0]); return 2; }
    en::charpipe::BakeOptions opt;
    for (int i = 4; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--lod2-ratio")) opt.lod2Ratio = float(std::atof(argv[i + 1]));
        else if (!std::strcmp(argv[i], "--lod2-error")) opt.lod2Error = float(std::atof(argv[i + 1]));
    }
    en::charpipe::BakeReport rep;
    std::string err;
    std::string lod1 = std::strcmp(argv[2], "-") ? argv[2] : "";
    if (!en::charpipe::bakeCharacter(argv[1], lod1, argv[3], opt, rep, &err)) { std::fprintf(stderr, "ERRO: %s\n", err.c_str()); return 1; }
    std::printf("%s: %d juntas, %zu clipes\n", argv[1], rep.jointCount, rep.clips.size());
    for (auto& l : rep.lods) std::printf("  %s: %zu vertices, %zu triangulos (erro rel. %.4f)\n", l.file.c_str(), l.vertices, l.triangles, l.relError);
    for (auto& w : rep.warnings) std::printf("  AVISO: %s\n", w.c_str());
    return 0;
}
