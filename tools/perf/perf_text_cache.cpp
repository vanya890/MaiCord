#include "perf_probe_internal.hpp"
#include "../../src/render/text/shaped_text_cache.hpp"
#include "maicord/text/fonts/session.hpp"

namespace maicord::perf::perf_probe_detail {
namespace {

constexpr u32 kHitIterations = 100'000;
constexpr u32 kMissIterations = 100'000;
constexpr u32 kFillIterations = 4'096;
constexpr u32 kInsertIterations = 4'096;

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

ShapedTextCacheRequest make_request(
    TextSystem* system,
    const TextStyleSpan* styles,
    const TextHitSpan* hit_spans,
    char* key) noexcept {
    return {system, {key, 8}, {styles, 1}, {hit_spans, 1}, 420, 120, 96, 1, 0, 0};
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
    CacheFixture fixture{};
    u64 hash = 0;
    ShapedText view{};
    char key[8]{};

    u32 fill_inserted = 0;
    const u64 fill_begin = qpc_now();
    for (u32 index = 0; index < kFillIterations; ++index) {
        encode_key(key, index);
        ShapedTextCacheRequest request = make_request(&system, styles, hit_spans, key);
        if (shaped_text_cache_find(cache, request, &hash, &view))
            continue;
        fill(&fixture, 16, static_cast<float>(index + 1));
        if (!shaped_text_cache_insert(cache, request, hash, &fixture.shaped))
            break;
        ++fill_inserted;
    }
    const u64 fill_end = qpc_now();

    char current_key[8]{};
    char older_key[8]{};
    char miss_key[8]{};
    encode_key(current_key, 4'095);
    encode_key(older_key, 3'583);
    encode_key(miss_key, 0xFFFFFFFFu);
    const ShapedTextCacheRequest current_request =
        make_request(&system, styles, hit_spans, current_key);
    const ShapedTextCacheRequest older_request =
        make_request(&system, styles, hit_spans, older_key);
    const ShapedTextCacheRequest miss_request =
        make_request(&system, styles, hit_spans, miss_key);

    u32 current_hits = 0;
    const u64 current_hit_begin = qpc_now();
    for (u32 index = 0; index < kHitIterations; ++index)
        current_hits += shaped_text_cache_find(cache, current_request, &hash, &view);
    const u64 current_hit_end = qpc_now();

    u32 older_hits = 0;
    const u64 older_hit_begin = qpc_now();
    for (u32 index = 0; index < kHitIterations; ++index)
        older_hits += shaped_text_cache_find(cache, older_request, &hash, &view);
    const u64 older_hit_end = qpc_now();

    u32 misses = 0;
    const u64 miss_begin = qpc_now();
    for (u32 index = 0; index < kMissIterations; ++index)
        misses += !shaped_text_cache_find(cache, miss_request, &hash, &view);
    const u64 miss_end = qpc_now();

    u32 inserted = 0;
    const u64 insert_begin = qpc_now();
    for (u32 index = 0; index < kInsertIterations; ++index) {
        encode_key(key, kFillIterations + index);
        ShapedTextCacheRequest request = make_request(&system, styles, hit_spans, key);
        if (shaped_text_cache_find(cache, request, &hash, &view))
            continue;
        fill(&fixture, 16, static_cast<float>(kFillIterations + index + 1));
        if (!shaped_text_cache_insert(cache, request, hash, &fixture.shaped))
            break;
        ++inserted;
    }
    const u64 insert_end = qpc_now();

    bool generations_valid = true;
    u32 entries = 0, glyphs = 0, key_bytes = 0;
    for (u32 index = 0; index < 2; ++index) {
        const ShapedTextGeneration& generation = cache->generations[index];
        generations_valid = generations_valid && generation.entry_count == kShapedTextCacheEntries &&
                            generation.glyph_count == kShapedTextCacheGlyphs &&
                            generation.run_count <= kShapedTextCacheRuns &&
                            generation.decoration_count <= kShapedTextCacheDecorations &&
                            generation.hit_count <= kShapedTextCacheHits &&
                            generation.key_byte_count <= kShapedTextCacheKeyBytes;
        entries += generation.entry_count;
        glyphs += generation.glyph_count;
        key_bytes += generation.key_byte_count;
    }
    const bool ok = cache->current < 2 && fill_inserted == kFillIterations &&
                    current_hits == kHitIterations && older_hits == kHitIterations &&
                    misses == kMissIterations && inserted == kInsertIterations &&
                    generations_valid && entries == 2 * kShapedTextCacheEntries &&
                    glyphs == 2 * kShapedTextCacheGlyphs;

    out.s("microbench name=shaped_text_cache");
    out.kv("bytes", sizeof(ShapedTextCache));
    out.kv("qpc_hz", g_probe.qpc_frequency);
    out.kv("create_us", microseconds(create_end - create_begin));
    out.kv("fill_ops", fill_inserted);
    out.kv("fill_ns_op", nanoseconds_per_operation(fill_end - fill_begin, fill_inserted));
    out.kv("current_hit_ops", kHitIterations);
    out.kv("current_hit_ns_op", nanoseconds_per_operation(current_hit_end - current_hit_begin, kHitIterations));
    out.kv("older_hit_ops", older_hits);
    out.kv("older_hit_ns_op", nanoseconds_per_operation(older_hit_end - older_hit_begin, kHitIterations));
    out.kv("miss_ops", misses);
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
