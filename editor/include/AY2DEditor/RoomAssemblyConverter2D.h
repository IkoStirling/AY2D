#pragma once

#include <AYResource/IConverter.h>

namespace ayt::resource {

/// ProjectBuild importer for a validated room recipe. Runtime AY2D remains
/// independent of the resource compiler.
class RoomAssemblyConverter2D final : public IConverter {
public:
    explicit RoomAssemblyConverter2D(std::string source) : _source(std::move(source)) {}
    void setSourcePath(const std::string& path) override { _source = path; }
    void setOutputDir(const std::string& path) override { _output = path; }
    void setLoadOption(LoadOption) override {}
    void setAssetRoot(const std::string& path) { _root = path; }
    ConversionResult convert() override;
    bool isValid() const override { return !_source.empty(); }
    const char* getSourceType() const override { return "RoomAssembly2D"; }
private:
    std::string _source, _output, _root;
};

} // namespace ayt::resource
