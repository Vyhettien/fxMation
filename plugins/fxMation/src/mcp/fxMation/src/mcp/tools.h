// The fx_* tools and fxmation:// resources, on top of a Backend.
#pragma once
#include <filesystem>

#include "capture/recorder.h"
#include "mcp/config.h"
#include "mcp/backend.h"
#include "mcp/server.h"

namespace fx {

class FxTools : public ToolHost {
public:
    // reader: makes the read-only screen reader fx_record polls from its own thread (default: a
    // DirectBackend, i.e. ReadProcessMemory, so recording never competes with the proxy pipe).
    // guide_dir: folder of the fxMation-*.md guides served as fxmation://guide resources (main passes
    // default_guide_dir(); empty = no guide resources). config: the plugin settings served as
    // fxmation://config (main passes load_config(default_config_path()); default = the defaults).
    explicit FxTools(Backend& backend, capture::Recorder::ReaderFactory reader = default_reader(),
                     std::filesystem::path guide_dir = {}, Config config = {})
        : be_(backend),
          guide_dir_(std::move(guide_dir)),
          config_(std::move(config)),
          device_recorder_(reader),
          recorder_(std::move(reader)) {}
    static capture::Recorder::ReaderFactory default_reader();
    json list_tools() override;
    json call_tool(const std::string& name, const json& args) override;
    json list_resources() override;
    std::optional<json> read_resource(const std::string& uri) override;
    std::string instructions() override;

private:
    json press(const json& args);
    json screen(const json& args);
    json status();
    json wait_idle(const json& args);
    json reset(const json& args);
    // ON and the wait until the restarted calculator takes keys again (blank screen, then the cursor).
    // Empty on success, else what went wrong.
    std::string restart(int timeout_ms);
    json read_memory(const json& args);
    json snapshot(const json& args);
    json headless(const json& args);  // fx_headless: hide/show/status of the emulator window
    // fx_record (LCD) and fx_record_device (whole calculator): the same actions on their own recorder.
    json record(const json& args, capture::Recorder& rec, bool device);
    json screen_content(int scale, bool ascii);  // image + text items for the current LCD

    Backend& be_;
    std::filesystem::path guide_dir_;
    Config config_;
    // Declared last: destroyed (and a running recording saved) first, the quick LCD one before the
    // whole-calculator one, in case the client does not wait long. Both can record at once.
    capture::Recorder device_recorder_;  // fx_record_device
    capture::Recorder recorder_;         // fx_record
};

// Memory the fx_read_memory tool may read: user RAM, SFRs and VRAM, and the exe mailbox/QR area.
bool memory_range_allowed(uint32_t addr, uint32_t n);

}  // namespace fx
