#include "perf_probe_internal.hpp"
#include "../../src/render/text/shaped_text_cache.hpp"
#include "maicord/text/fonts/session.hpp"

namespace maicord::perf::perf_probe_detail {
namespace {

constexpr u32 kHitIterations = 100'000;
constexpr u32 kMissIterations = 100'000;
constexpr u32 kInsertIterations = 4'095;

struct CacheFixture {
    TextGlyph glyphs[64];
    TextRun runs[4];
    TextDecoration decorations[4];
    TextHitRegion hits[4];
    ShapedText shaped;
};

void fill(CacheFixture* fixture, u32 glyph_count, float marker) noexcept {
    *fixture = {};
    ShapedText& shaped = fixture->shaped;
    shaped.glyphs = fixture->glyphs;
    shaped.runs = fixture->runs;
    shaped.decorations = fixture->decorations;
    shaped.hit_regions = fixture->hits;
    shaped.glyph_capacity = 64;
    shaped.run_capacity = shaped.decoration_capacity = shaped.hit_region_capacity = 4;
    for (u32 index = 0; index < glyph_count; ++index)
        fixture->glyphs[index] = {marker + static_cast<float>(index), 0, 0, static_cast<u16>(index), 0};
    shaped.glyph_count = glyph_count;
    fixture->runs[0] = {};
    fixture->runs[0].glyph_count = glyph_count;
    fixture->runs[0].baseline_x = marker;
    shaped.run_count = 1;
    fixture->decorations[0] = {1, 2, 3, 4, 0, TextDecorationKind::background, 0, 0, 0};
    shaped.decoration_count = 1;
    fixture->hits[0] = {0, 0, 10, 10, 0xFFFFu, 0};
    shaped.hit_region_count = 1;
    shaped.width = marker * 2;
    shaped.height = 18;
    shaped.line_count = 1;
}

void encode_key(char* output, u32 value) noexcept {
    constexpr char digits[] = "0123456789abcdef";
    for (u32 index = 0; index < 8; ++index)
        output[index] = digits[(value >> ((7 - index) * 4)) & 15u];
}

u64 nanoseconds_per_operation(u64 ticks, u32 operations) noexcept {
    if (!g_probe.qpc_frequency || !operations)
        return 0;
    return (ticks * 1'000'000'000ull / g_probe.qpc_frequency) / operations;
}

u64 microseconds(u64 ticks) noexcept {
    if (!g_probe.qpc_frequency)
        return 0;
    return ticks * 1'000'000ull / g_probe.qpc_frequency;
}

} // namespace

void report_text_cache_microbench() noexcept {
    Out& out = g_out;
    const u64 create_begin = qpc_now();
    ShapedTextCache* cache = shaped_text_cache_create();
    const u64 create_end = qpc_now();
    if (!cache) {
        out.s("microbench name=shaped_text_cache status=allocation_failed\n");
        return;
    }

    TextSystem system{};
    system.em_size = 14;
    const TextStyleSpan styles[] = {{0, 8, text_style_bold}};
    const TextHitSpan hit_spans[] = {{1, 3, 0, 0}};
    const ShapedTextCacheRequest base{
        &system, utf8_literal("maicord-cache-benchmark-hit"), {styles, 1}, {hit_spans, 1},
        420, 120, 96, 1, 0, 0};
    u64 hash = 0;
    ShapedText view{};
    CacheFixture fixture{};
    fill(&fixture, 16, 1);
    const bool setup = !shaped_text_cache_find(cache, base, &hash, &view) &&
                       shaped_text_cache_insert(cache, base, hash, &fixture.shaped);
    if (!setup) {
        out.s("microbench name=shaped_text_cache status=setup_failed\n");
        shaped_text_cache_destroy(&cache);
        return;
    }

    u32 hits = 0;
    const u64 hit_begin = qpc_now();
    for (u32 index = 0; index < kHitIterations; ++index)
        hits += shaped_text_cache_find(cache, base, &hash, &view);
    const u64 hit_end = qpc_now();

    ShapedTextCacheRequest miss = base;
    miss.text = utf8_literal("maicord-cache-benchmark-miss");
    u32 misses = 0;
    const u64 miss_begin = qpc_now();
    for (u32 index = 0; index < kMissIterations; ++index)
        misses += !shaped_text_cache_find(cache, miss, &hash, &view);
    const u64 miss_end = qpc_now();

    char key[8]{};
    u32 inserted = 0;
    const u64 insert_begin = qpc_now();
    for (u32 index = 0; index < kInsertIterations; ++index) {
        encode_key(key, index);
        ShapedTextCacheRequest request = base;
        request.text = {key, sizeof(key)};
        if (shaped_text_cache_find(cache, request, &hash, &view))
            continue;
        fill(&fixture, 16, static_cast<float>(index + 2));
        if (!shaped_text_cache_insert(cache, request, hash, &fixture.shaped))
            break;
        ++inserted;
    }
    const u64 insert_end = qpc_now();

    bool generations_valid = true;
    u32 entries = 0, glyphs = 0, key_bytes = 0;
    for (u32 index = 0; index < 2; ++index) {
        const ShapedTextGeneration& generation = cache->generations[index];
        generations_valid = generations_valid && generation.entry_count <= kShapedTextCacheEntries &&
                            generation.glyph_count <= kShapedTextCacheGlyphs &&
                            generation.run_count <= kShapedTextCacheRuns &&
                            generation.decoration_count <= kShapedTextCacheDecorations &&
                            generation.hit_count <= kShapedTextCacheHits &&
                            generation.key_byte_count <= kShapedTextCacheKeyBytes;
        entries += generation.entry_count;
        glyphs += generation.glyph_count;
        key_bytes += generation.key_byte_count;
    }
    const bool ok = cache->current < 2 && hits == kHitIterations && misses == kMissIterations &&
                    inserted == kInsertIterations && generations_valid &&
                    entries == 2 * kShapedTextCacheEntries &&
                    glyphs == 2 * kShapedTextCacheGlyphs;

    out.s("microbench name=shaped_text_cache");
    out.kv("bytes", sizeof(ShapedTextCache));
    out.kv("qpc_hz", g_probe.qpc_frequency);
    out.kv("create_us", microseconds(create_end - create_begin));
    out.kv("hit_ops", kHitIterations);
    out.kv("hit_ns_op", nanoseconds_per_operation(hit_end - hit_begin, kHitIterations));
    out.kv("miss_ops", kMissIterations);
    out.kv("miss_ns_op", nanoseconds_per_operation(miss_end - miss_begin, kMissIterations));
    out.kv("insert_ops", inserted);
    out.kv("find_insert_ns_op", nanoseconds_per_operation(insert_end - insert_begin, inserted));
    out.kv("live_entries", entries);
    out.kv("live_glyphs", glyphs);
    out.kv("live_key_bytes", key_bytes);
    out.kv("ok", ok ? 1 : 0);
    out.s("\n");
    for (u32 index = 0; index < 2; ++index) {
        const ShapedTextGeneration& generation = cache->generations[index];
        out.s("microbench_cache_generation");
        out.kv("index", index);
        out.kv("entries", generation.entry_count);
        out.kv("glyphs", generation.glyph_count);
        out.kv("runs", generation.run_count);
        out.kv("decorations", generation.decoration_count);
        out.kv("hit_regions", generation.hit_count);
        out.kv("key_bytes", generation.key_byte_count);
        out.s("\n");
    }
    shaped_text_cache_destroy(&cache);
}

} // namespace maicord::perf::perf_probe_detail
