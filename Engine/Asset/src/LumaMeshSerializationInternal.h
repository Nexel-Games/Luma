#pragma once

#include <istream>
#include <ostream>

#include "Luma/Asset/LumaMesh.h"

namespace Luma::LumaMeshIO::Detail {

bool WritePayload(std::ostream& stream, const LumaMeshData& mesh);
bool ReadPayload(std::istream& stream, LumaMeshData& mesh, u32 version);

}  // namespace Luma::LumaMeshIO::Detail
