#ifndef CS_ASSET_CONVERSION_HPP
#define CS_ASSET_CONVERSION_HPP
#include "CSModOverlay.hpp"
#include <limits>
#include <utility>

namespace colorsplash {
// Build-linked, explicit data conversion only. Detection identifies a resource
// container, not proof that its dimensions, compression, contents or game
// material semantics are valid. Raw compatible replacements need no conversion.
enum class ModResourceKind { unknown, png, dds, ktx1, ktx2, gx2Texture, bfres, blockedExecutable };
inline ModResourceKind detectModResource(const std::vector<std::uint8_t> &p) {
    if (blockedModMagic(p)) return ModResourceKind::blockedExecutable;
    auto has=[&](std::initializer_list<std::uint8_t> v) { return p.size()>=v.size() && std::equal(v.begin(),v.end(),p.begin()); };
    if(has({0x89,'P','N','G',0x0d,0x0a,0x1a,0x0a})) return ModResourceKind::png;
    if(has({'D','D','S',' '})) return ModResourceKind::dds;
    if(has({0xab,'K','T','X',' ','1','1',0xbb,0x0d,0x0a,0x1a,0x0a})) return ModResourceKind::ktx1;
    if(has({0xab,'K','T','X',' ','2','0',0xbb,0x0d,0x0a,0x1a,0x0a})) return ModResourceKind::ktx2;
    if(has({'G','f','x','2'})) return ModResourceKind::gx2Texture;
    if(has({'F','R','E','S'})) return ModResourceKind::bfres;
    return ModResourceKind::unknown;
}
struct ModConversionRequest {
    std::string path, sourceSHA256, converterID, converterVersion, targetFormat, rendererCompatibility;
    ModTarget title;
    ModResourceKind inputKind = ModResourceKind::unknown;
    std::uintmax_t maxOutputBytes = 0;
};
// String identity to SHA-256 with trusted host hashing; do not use as a file path.
// Include actual converter version, source digest, location, format and target
// renderer compatibility. New source/renderer/format/converter = different key.
inline std::optional<std::string> modConversionIdentity(const ModConversionRequest &r) {
    if(!validModRelative(r.path)||blockedModFileName(modfs::path(r.path).filename().string())||!modHex(r.sourceSHA256,64)||!validModID(r.converterID)||
       !supportedColorSplashTitle(r.title.titleID)||!r.maxOutputBytes||r.inputKind==ModResourceKind::blockedExecutable||r.inputKind==ModResourceKind::unknown||
       r.converterVersion.empty()||r.targetFormat.empty()||r.rendererCompatibility.empty()) return {};
    std::string key="CSdata-conversion-v1";
    for(const auto &s:{r.path,r.sourceSHA256,r.converterID,r.converterVersion,r.targetFormat,r.rendererCompatibility,modLower(r.title.titleID),std::to_string(r.title.version),std::to_string(static_cast<unsigned>(r.inputKind)),std::to_string(r.maxOutputBytes)}) {
        if(s.size()>2048) return {};
        key+=std::to_string(s.size())+':'+s;
    }
    return key;
}
// Adapter for a future vetted/compiled-in converter; no external code plugins,
// scripts or arbitrary executable conversion, no executable output. Actual
// title-compatible resource converter still requires game-format evidence.
struct ModDataConverter {
    virtual ~ModDataConverter() = default;
    virtual std::string stableID() const = 0;
    virtual std::string version() const = 0;
    virtual bool supports(ModResourceKind from,const std::string &targetFormat) const = 0;
    // Read immutable bytes, write bounded data into host-owned staging memory.
    // Implementations must honor maxOutputBytes during decode and output.
    virtual std::optional<std::vector<std::uint8_t>> convert(const ModConversionRequest &,const std::vector<std::uint8_t> &source) const = 0;
    // Verify actual output format/container semantics, not just its name/magic.
    virtual bool validateOutput(const ModConversionRequest &,const std::vector<std::uint8_t> &) const = 0;
};
inline std::optional<std::vector<std::uint8_t>> convertModDataExplicitly(const ModConversionRequest &req,const std::vector<std::uint8_t> &source,const ModDataConverter &linked) {
    // Caller verifies req.sourceSHA256 against this exact input and enforces
    // input/decoded resource size prior to invoking the approved converter.
    if(!modConversionIdentity(req)||source.empty()||detectModResource(source)!=req.inputKind||linked.stableID()!=req.converterID||linked.version()!=req.converterVersion||!linked.supports(req.inputKind,req.targetFormat)) return {};
    auto output=linked.convert(req,source);
    if(!output || output->empty() || output->size()>req.maxOutputBytes || blockedModMagic(*output) || !linked.validateOutput(req,*output)) return {};
    return output;
}
} // namespace colorsplash
#endif
