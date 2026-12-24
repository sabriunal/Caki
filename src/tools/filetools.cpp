#include "tools.h"

#include "core/categories.h"
#include "core/checksum.h"

namespace caki {
namespace {

class Checksum : public Tool
{
public:
    Checksum()
    {
        id = u"checksum"_s;
        view = View::Checksum;
        icon = u"fingerprint-symbolic"_s;
        name = _("File Checksums");
        category = categories::files();
        description = _("Computes the hash of files and downloads. A download is only read, not saved.");
        hasOutput = false;
        options = {Option::choice(u"algorithm"_s, _("Algorithm"), u"sha256"_s, checksum::algorithms())};
    }
};

} // namespace

void addFileTools(ToolList &tools)
{
    tools.push_back(std::make_unique<Checksum>());
}

} // namespace caki
