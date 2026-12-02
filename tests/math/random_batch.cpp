#include "test.hpp"

#include <memory>
#include <vector>

namespace stratum::math::test {
void RandomCases(Check& c) {
    constexpr std::array<std::uint32_t,6> expected{
        0xa15c02b7u,0x7b47f409u,0xba1d3330u,0x83d2f293u,0xbfa4784bu,0xcbed606eu
    };
    constexpr auto first = [] { Random r(42,54); return r.NextU32(); };
    static_assert(first() == expected[0]);
    Random a(42,54), b(42,54), other(42,55), alias(42,54+(1ULL<<63));
    bool different = false;
    for (std::size_t i=0; i<expected.size(); ++i) {
        const auto value = a.NextU32();
        c.Case(i,42,54,value,expected[i]);
        c.That(value == expected[i] && b.NextU32() == value && alias.NextU32() == value,
               "PCG known outputs, same seed and stream");
        different |= other.NextU32() != value;
    }
    c.That(different,"stream separation");

    Random rejection(42,54);
    c.That(rejection.NextU32() == expected[0], "establish rejection starting word");
    c.That(rejection.TryUniformU32(0,0x80000000u) == 0x3a1d332fu &&
           rejection.NextU32() == expected[3], "word below threshold consumed before returned result");

    Random full(42,54), comparand(42,54);
    c.That(full.TryUniformU32(0,UINT32_MAX) == comparand.NextU32() &&
           full.TryUniformU32(77,77) == 77u, "full and singleton integer ranges");
    Random invalid(42,54);
    c.That(!invalid.TryUniformU32(5,4) && !invalid.TryUniformFloat(0,0) &&
           !invalid.TryUniformFloat(nan,1) && !invalid.TryUniformFloat(0,inf) &&
           invalid.NextU32() == expected[0], "invalid ranges never consume state");
    Random floats(42,54);
    c.That(floats.NextFloat01() == static_cast<float>(0xa15c02u) / 16777216.0f, "fixed float bits");
    const float upper = std::nextafter(1.0f,2.0f);
    for (std::size_t i=0; i<cases; ++i) {
        const auto value = floats.NextFloat01();
        c.That(value >= 0 && value < 1 && floats.TryUniformFloat(1,upper) == 1,
               "strict half-open range including rounding at adjacent floats");
        const auto u = c.Value(floats.TryUniformU32(13,19),"bounded integer");
        c.That(13 <= u && u <= 19,"integer endpoints");
    }
}

void Batches(Check& c) {
    constexpr std::size_t size = cases + 1;
    constexpr std::size_t offset = 1;
    struct alignas(16) Unaligned {
        float pad{};
        std::array<Vec4,size> vectors{};
        std::array<Mat4,size> matrices{};
        std::array<float,3> padding{};
    };
    // Offset both arrays by one scalar from their 16-byte-aligned allocation.
    auto left = std::make_unique<Unaligned>();
    auto right = std::make_unique<Unaligned>();
    c.That(reinterpret_cast<std::uintptr_t>(left->vectors.data()) % 16 == 4 &&
           reinterpret_cast<std::uintptr_t>(right->matrices.data()) % 16 == 4, "unaligned fixture");
    Random r(seed,7);
    for (std::size_t i=0; i<size; ++i) {
        left->vectors[i] = {Uniform(r),Uniform(r),Uniform(r),Uniform(r)};
        right->vectors[i] = {Uniform(r),Uniform(r),Uniform(r),Uniform(r)};
        for (std::size_t j=0; j<16; ++j) {
            left->matrices[i].data()[j] = Uniform(r,-2,2);
            right->matrices[i].data()[j] = Uniform(r,-2,2);
        }
    }
    std::vector<float> scalar(size+offset,99), simd(size+offset,99);
    auto s = std::span(scalar).subspan(offset), v = std::span(simd).subspan(offset);
    c.That(Dot4BatchScalar(left->vectors,right->vectors,s) && Dot4BatchSse2(left->vectors,right->vectors,v),
           "aligned and unaligned batch inputs supported");
    auto a = std::vector<Mat4>(size+offset), b = std::vector<Mat4>(size+offset);
    a.front() = b.front() = Mat4::Identity();
    auto ma = std::span(a).subspan(offset), mb = std::span(b).subspan(offset);
    c.That(Multiply4BatchScalar(left->matrices,right->matrices,ma) &&
           Multiply4BatchSse2(left->matrices,right->matrices,mb), "odd matrix batch");
    c.That(scalar.front() == 99 && simd.front() == 99 &&
           a.front() == Mat4::Identity() && b.front() == Mat4::Identity(), "guards unchanged");
    double dotComparison = 0, mulComparison = 0, dotReference = 0, mulReference = 0;
    for (std::size_t i=0; i<size; ++i) {
        const auto l = left->vectors[i], r4 = right->vectors[i];
        c.Case(i,l.x,l.y,l.z,l.w,r4.x,r4.y,r4.z,r4.w);
        const double product = static_cast<double>(l.x)*r4.x + static_cast<double>(l.y)*r4.y +
                               static_cast<double>(l.z)*r4.z + static_cast<double>(l.w)*r4.w;
        dotComparison = std::max(dotComparison,c.Near(v[i],s[i],"dot scalar vs packed"));
        dotReference = std::max(dotReference,c.Near(v[i],product,"dot double oracle"));
        for (std::size_t row=0; row<4; ++row)
            for (std::size_t col=0; col<4; ++col) {
                double reference = 0;
                for (std::size_t k=0; k<4; ++k)
                    reference += static_cast<double>(left->matrices[i](row,k))*right->matrices[i](k,col);
                mulComparison = std::max(mulComparison,c.Near(mb[i](row,col),ma[i](row,col),"matmul paths"));
                mulReference = std::max(mulReference,c.Near(mb[i](row,col),reference,"matmul double oracle"));
            }
    }
    c.That(Dot4BatchSse2({}, {}, {}) && Multiply4BatchSse2({}, {}, {}), "empty batch");
    const auto sentinel = b[1];
    c.That(!Multiply4BatchSse2(left->matrices,right->matrices,mb.first(size-1)) && b[1] == sentinel &&
           !Dot4BatchScalar(left->vectors,right->vectors,s.first(1)), "length mismatch without writes");
    c.That(Multiply4BatchSse2(left->matrices,right->matrices,right->matrices), "exact in-place on B");
    c.That(right->matrices.back() == mb.back(), "in-place matches separate result");
    std::array<Mat4,3> overlap{};
    overlap[0] = overlap[1] = Mat4::Identity();
    const auto same = std::span(overlap);
    c.That(!Multiply4BatchSse2(same.first(2),same.first(2),same.last(2)) &&
           !Multiply4BatchScalar(same.first(2),same.first(2),same.last(2)) &&
           overlap[1] == Mat4::Identity() && overlap[2] == Mat4::Zero(), "partial alias rejected");
    Check::Metric("batch",size,"dot_scalar_vs_sse2_max_abs",dotComparison);
    Check::Metric("batch",size,"mul_scalar_vs_sse2_max_abs",mulComparison);
    Check::Metric("batch",size,"dot_ref_max_abs",dotReference);
    Check::Metric("batch",size,"mul_ref_max_abs",mulReference);
    std::cout << "BATCH_BACKEND " << (HasSse2Batch() ? "SSE2" : "scalar fallback") << '\n';
}
}
