#!/usr/bin/env python3
"""Generate a Linux mesh-dispatch probe without changing the translated guest source."""

import argparse
from pathlib import Path


TARGET = "void sub_0055F690(void)\n{"
# Guest return addresses identify the seven calls within the shared dispatcher.
DISPATCH_RETURNS = (
    "00560CB4", "00560CC2", "00560CCE", "00560CDC", "00560CF2", "00560D08", "00560D14"
)
PROBE = r'''#include <stdio.h>
extern volatile uint32_t g_host_frames;

static void probe_branch(unsigned branch)
{
    static _Thread_local unsigned count[7], last_bucket;
    unsigned bucket = g_host_frames / 60;
    if (bucket != last_bucket) {
        fprintf(stderr, "[mesh dispatch] frame %u: %u %u %u %u %u %u %u\n",
                g_host_frames, count[0], count[1], count[2], count[3],
                count[4], count[5], count[6]);
        for (unsigned i = 0; i < 7; ++i) count[i] = 0;
        last_bucket = bucket;
    }
    ++count[branch];
}

static void probe_mesh_body(void);
void sub_0055F690(void)
{
    static _Thread_local unsigned calls, triangles, uniform, uniform_triangles;
    static _Thread_local unsigned frame_mark;
    /* 0x0055F690 reads 30-byte triangles with three remapped matrix selectors. */
    uint32_t node = MEM32(esp + 4);
    uint32_t remap = MEM32(MEM32(esp + 16) + 4);
    uint32_t count = MEM32(node + 12);
    uint32_t records = MEM32(node + 16);
    if (count && count <= 65536 && records && remap) {
        uint32_t matrix = MEM16(remap + 2u * MEM16(records + 8));
        int one_matrix = 1;
        for (uint32_t i = 0; i < count && one_matrix; ++i) {
            uint32_t record = records + i * 30u;
            for (unsigned j = 0; j < 3; ++j) {
                unsigned selector = MEM16(record + 8u + j * 10u);
                if (MEM16(remap + 2u * selector) != matrix) {
                    one_matrix = 0;
                    break;
                }
            }
        }
        ++calls;
        triangles += count;
        uniform += one_matrix;
        if (one_matrix) uniform_triangles += count;
        if (g_host_frames / 60 != frame_mark) {
            frame_mark = g_host_frames / 60;
            fprintf(stderr, "[mesh source] frame %u: calls %u, uniform %u, triangles %u, uniform triangles %u\n",
                    g_host_frames, calls, uniform, triangles, uniform_triangles);
            calls = triangles = uniform = uniform_triangles = 0;
        }
    }
    probe_mesh_body();
}
static void probe_mesh_body(void)
{'''


CACHE_PATH_HOOKS = (
    ('void sub_0055F1A0(void)\n{',
     r'''#include <stdio.h>
extern volatile uint32_t g_host_frames;
static _Thread_local unsigned mesh_bucket, mesh_count[3];
void sub_0055F1A0(void)
{'''),
    ('loc_0055F1A0: ;',
     r'''loc_0055F1A0: ;
    unsigned mesh_path = 0;'''),
    ('loc_0055F229: ;',
     r'''loc_0055F229: ;
    mesh_path = 2;'''),
    ('loc_0055F240: ;',
     r'''loc_0055F240: ;
    if (!mesh_path) mesh_path = 1;'''),
    ('loc_0055F47E: ;',
     r'''loc_0055F47E: ;
    ++mesh_count[mesh_path];
    if (g_host_frames / 60 != mesh_bucket) {
        mesh_bucket = g_host_frames / 60;
        fprintf(stderr, "[mesh work] frame %u: reuse %u, refresh %u, rebuild %u\n",
                g_host_frames, mesh_count[0], mesh_count[1], mesh_count[2]);
        for (unsigned i=0; i<3; ++i) mesh_count[i]=0;
    }'''),
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("guest", type=Path, help="generated C unit containing the mesh routines")
    parser.add_argument("output", type=Path, help="instrumented copy for the Linux probe")
    parser.add_argument("--cache-paths", action="store_true",
                        help="count stored, refreshed and rebuilt geometry in 0x0055F1A0")
    args = parser.parse_args()
    if args.guest.resolve() == args.output.resolve():
        parser.error("output must be different from the generated source")
    source = args.guest.read_text()
    if args.cache_paths:
        if "mesh_count[3]" in source:
            parser.error("expected a guest without cache path instrumentation")
        for marker, hook in CACHE_PATH_HOOKS:
            if source.count(marker) != 1:
                parser.error(f"expected exactly one cache path marker {marker!r}")
            source = source.replace(marker, hook, 1)
        args.output.write_text(source)
        return
    if source.count(TARGET) != 1 or "probe_mesh_body(" in source:
        parser.error("expected a single uninstrumented 0x0055F690 definition")
    source = source.replace(TARGET, PROBE, 1)
    for branch, address in enumerate(DISPATCH_RETURNS):
        instruction = f"    PUSH32(esp, 0x{address}u); RECOMP_ABI_CALL("
        if source.count(instruction) != 1:
            parser.error(f"expected a single dispatch call returning to 0x{address}")
        source = source.replace(instruction, f"    probe_branch({branch});\n{instruction}", 1)
    args.output.write_text(source)


if __name__ == "__main__":
    main()
