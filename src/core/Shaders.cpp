#include "core/Shaders.h"

#include <cctype>
#include <format>
#include <set>

namespace eu4cp {
namespace {

constexpr std::string_view kSample = "tex2D(";

bool IsName(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

// Works in GLSL and HLSL, by the game's own defines. The step to a neighbour is one pixel of the screen, because these
// shaders do not know the size of the picture. The result stays between the neighbours, so edges get no halo.
// Where the picture ends, smooth sampling mixes in the colour of its transparent part, often white: there the colour comes
// from the most opaque neighbour.
std::string SharpFunction(const std::string& sampler) {
    std::string text = R"(
		float4 Eu4cpSharp@( float2 uv )
		{
			float2 dx = ddx( uv );
			float2 dy = ddy( uv );
			float4 c = tex2D( @, uv );
			float4 l = tex2D( @, uv - dx );
			float4 r = tex2D( @, uv + dx );
			float4 u = tex2D( @, uv - dy );
			float4 d = tex2D( @, uv + dy );
			float4 lowest = min( c, min( min( l, r ), min( u, d ) ) );
			float4 highest = max( c, max( max( l, r ), max( u, d ) ) );
			float4 sharp = clamp( c + c - ( l + r + u + d ) * 0.25, lowest, highest );
			float4 h = l.a > r.a ? l : r;
			float4 v = u.a > d.a ? u : d;
			float4 inner = h.a > v.a ? h : v;
			float own = clamp( 4.0 * c.a / max( highest.a, 0.001 ) - 3.0, 0.0, 1.0 );
			sharp.rgb = inner.rgb + ( sharp.rgb - inner.rgb ) * own;
			return sharp;
		}
)";
    for (size_t at = text.find('@'); at != std::string::npos; at = text.find('@', at))
        text.replace(at, 1, sampler);
    return text;
}

// The code of one MainCode block, with its samplings replaced; empty if there are none.
std::string SharpCode(std::string_view code) {
    std::string body;
    std::set<std::string> samplers;
    size_t from = 0;
    for (size_t at = code.find(kSample); at != std::string_view::npos; at = code.find(kSample, at + 1)) {
        const size_t name = code.find_first_not_of(" \t", at + kSample.size());
        size_t end        = name;
        while (end < code.size() && IsName(code[end]))
            ++end;
        const size_t comma = code.find_first_not_of(" \t", end);
        if ((at > 0 && IsName(code[at - 1])) || end == name || comma == std::string_view::npos || code[comma] != ',')
            continue;
        const std::string sampler(code.substr(name, end - name));
        samplers.insert(sampler);
        body += code.substr(from, at - from);
        body += std::format("Eu4cpSharp{}(", sampler);
        from = comma + 1;
    }
    if (samplers.empty())
        return {};
    std::string text;
    for (const std::string& sampler : samplers)
        text += SharpFunction(sampler);
    return text + body + std::string(code.substr(from));
}

// MagFilter and MinFilter "Point" to "Linear".
void SmoothFilters(std::string& shader) {
    for (const std::string_view key : {"MagFilter", "MinFilter"})
        for (size_t at = shader.find(key); at != std::string::npos; at = shader.find(key, at + 1)) {
            const size_t value = shader.find_first_not_of(" \t=", at + key.size());
            if (value != std::string::npos &&
                (shader.compare(value, 7, "\"Point\"") == 0 || shader.compare(value, 7, "\"point\"") == 0))
                shader.replace(value, 7, "\"Linear\"");
        }
}

} // namespace

std::string WithSharpPictures(std::string_view shader) {
    std::string result;
    size_t from = 0;
    for (size_t main = shader.find("MainCode"); main != std::string_view::npos; main = shader.find("MainCode", from)) {
        const size_t open  = shader.find("[[", main);
        const size_t close = open == std::string_view::npos ? open : shader.find("]]", open);
        if (close == std::string_view::npos)
            break;
        const auto code  = shader.substr(open + 2, close - open - 2);
        const auto sharp = SharpCode(code);
        result += shader.substr(from, open + 2 - from);
        result += sharp.empty() ? std::string(code) : sharp;
        from = close;
    }
    if (!result.contains("Eu4cpSharp"))
        return {};
    result += shader.substr(from);
    SmoothFilters(result);
    return result;
}

std::string WithSmoothPictures(std::string_view shader) {
    std::string result(shader);
    SmoothFilters(result);
    return result == shader ? std::string() : result;
}

} // namespace eu4cp
