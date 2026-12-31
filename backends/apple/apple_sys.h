// Web2Native — servicios del sistema en macOS e iOS (protocolo en core/system.h).
#pragma once
#include <functional>
#include <map>
#include "apple_common.h"
namespace w2n::apple {
struct SysHost {  // lo que cambia entre AppKit y UIKit
    std::function<id(uint32_t view)> media;  // vista de tipo Video (nil si no existe)
    std::function<id()> parent;              // NSWindow o UIViewController donde se abren las ventanas propias
};
class SysTable {
public:
    SysHost host; SysTable(); ~SysTable(); bool run(uint32_t id, const std::string& op, const std::string& json, std::string data, const SysReply& r); std::shared_ptr<Surface2D> frame(uint32_t id);
private:
    std::map<uint32_t, id> all_;
};
}  // namespace w2n::apple
