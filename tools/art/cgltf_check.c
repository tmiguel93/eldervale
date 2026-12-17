// Valida um GLB de personagem usando cgltf (a mesma lib do native/ do Eldervale).
// Build: gcc -O2 -o cgltf_check tools/art/cgltf_check.c -lm -I<dir com cgltf.h v1.15>
// Uso:   cgltf_check personagem.glb [--min-clips N] [--min-joints N] [--max-tris N]   (--min-clips 0 = LOD sem animacao)
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int fail = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FALHA: " __VA_ARGS__); printf("\n"); fail++; } } while (0)

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "uso: %s arquivo.glb [--min-clips N] [--min-joints N]\n", argv[0]); return 2; }
  int min_clips = 9, min_joints = 40, max_tris = 0;
  for (int i = 2; i + 1 < argc; i += 2) {
    if (!strcmp(argv[i], "--min-clips")) min_clips = atoi(argv[i + 1]);
    if (!strcmp(argv[i], "--min-joints")) min_joints = atoi(argv[i + 1]);
    if (!strcmp(argv[i], "--max-tris")) max_tris = atoi(argv[i + 1]);
  }
  cgltf_options opt; memset(&opt, 0, sizeof opt);
  cgltf_data *d = NULL;
  cgltf_result r = cgltf_parse_file(&opt, argv[1], &d);
  CHECK(r == cgltf_result_success, "parse_file=%d", r);
  if (r != cgltf_result_success) return 1;
  r = cgltf_load_buffers(&opt, d, argv[1]);
  CHECK(r == cgltf_result_success, "load_buffers=%d", r);
  CHECK(cgltf_validate(d) == cgltf_result_success, "cgltf_validate");
  size_t verts = 0, tris = 0, prims = 0;
  for (size_t m = 0; m < d->meshes_count; m++) {
    for (size_t p = 0; p < d->meshes[m].primitives_count; p++) {
      cgltf_primitive *pr = &d->meshes[m].primitives[p];
      prims++;
      cgltf_accessor *pos = NULL, *jt = NULL, *wt = NULL, *uv = NULL;
      for (size_t a = 0; a < pr->attributes_count; a++) {
        cgltf_attribute *at = &pr->attributes[a];
        if (at->type == cgltf_attribute_type_position) pos = at->data;
        if (at->type == cgltf_attribute_type_joints && at->index == 0) jt = at->data;
        if (at->type == cgltf_attribute_type_weights && at->index == 0) wt = at->data;
        if (at->type == cgltf_attribute_type_texcoord && at->index == 0) uv = at->data;
      }
      CHECK(pos && uv, "malha %s sem POSITION/TEXCOORD_0", d->meshes[m].name ? d->meshes[m].name : "?");
      if (!pos) continue;
      verts += pos->count;
      if (pr->indices) tris += pr->indices->count / 3;
      if (d->skins_count) {
        CHECK(jt && wt, "malha %s sem JOINTS_0/WEIGHTS_0", d->meshes[m].name ? d->meshes[m].name : "?");
        if (jt && wt) {
          size_t bad_j = 0, bad_w = 0;
          size_t nj = d->skins[0].joints_count;
          for (size_t v = 0; v < jt->count; v++) {
            cgltf_uint j[4]; cgltf_float w[4];
            cgltf_accessor_read_uint(jt, v, j, 4);
            cgltf_accessor_read_float(wt, v, w, 4);
            float s = w[0] + w[1] + w[2] + w[3];
            for (int k = 0; k < 4; k++) if (w[k] > 0 && j[k] >= nj) bad_j++;
            if (fabsf(s - 1.0f) > 0.02f) bad_w++;
          }
          CHECK(bad_j == 0, "%zu indices de junta fora do skin", bad_j);
          CHECK(bad_w == 0, "%zu vertices com soma de pesos != 1", bad_w);
        }
      }
    }
  }
  size_t joints = d->skins_count ? d->skins[0].joints_count : 0;
  printf("arquivo: %s\n", argv[1]);
  printf("meshes=%zu primitivas=%zu vertices=%zu triangulos=%zu\n", d->meshes_count, prims, verts, tris);
  printf("materiais=%zu texturas=%zu imagens=%zu skins=%zu juntas=%zu\n", d->materials_count, d->textures_count, d->images_count, d->skins_count, joints);
  CHECK(d->skins_count == 1, "esperado 1 skin");
  CHECK((int)joints >= min_joints, "juntas=%zu < %d", joints, min_joints);
  const char *need[] = {"pelvis", "spine_01", "spine_03", "head", "upperarm_l", "hand_r", "thigh_l", "foot_r"};
  for (size_t i = 0; i < sizeof need / sizeof *need; i++) {
    int found = 0;
    for (size_t j = 0; j < joints; j++) if (d->skins[0].joints[j]->name && !strcmp(d->skins[0].joints[j]->name, need[i])) found = 1;
    CHECK(found, "junta obrigatoria ausente: %s", need[i]);
  }
  for (size_t i = 0; i < d->images_count; i++) {
    cgltf_image *im = &d->images[i];
    CHECK(im->buffer_view != NULL || im->uri != NULL, "imagem %zu sem dados", i);
  }
  printf("animacoes=%zu\n", d->animations_count);
  CHECK((int)d->animations_count >= min_clips, "clipes=%zu < %d", d->animations_count, min_clips);
  if (max_tris) CHECK((int)tris <= max_tris, "triangulos=%zu > %d", tris, max_tris);
  const char *need_clip[] = {"idle", "walk", "run", "attack1", "attack2", "cast", "hit", "death", "dodge"};
  for (size_t i = 0; i < sizeof need_clip / sizeof *need_clip; i++) {
    int found = 0;
    for (size_t a = 0; a < d->animations_count; a++) if (d->animations[a].name && !strcmp(d->animations[a].name, need_clip[i])) found = 1;
    if (min_clips == 0) continue;
    CHECK(found, "clipe obrigatorio ausente: %s", need_clip[i]);
  }
  for (size_t a = 0; a < d->animations_count; a++) {
    cgltf_animation *an = &d->animations[a];
    float tmax = 0; size_t keys = 0;
    for (size_t c = 0; c < an->channels_count; c++) {
      cgltf_accessor *in = an->channels[c].sampler->input;
      float mn = 0, mx = 0;
      if (in->has_max) mx = in->max[0];
      if (mx > tmax) tmax = mx;
      keys += in->count;
      (void)mn;
    }
    printf("  clip %-13s canais=%3zu keys=%5zu duracao=%.3fs\n", an->name ? an->name : "?", an->channels_count, keys, tmax);
    CHECK(an->channels_count > 0 && tmax > 0.0f, "clip %s vazio", an->name ? an->name : "?");
  }
  cgltf_free(d);
  printf(fail ? "RESULTADO: REPROVADO (%d falhas)\n" : "RESULTADO: APROVADO\n", fail);
  return fail ? 1 : 0;
}
