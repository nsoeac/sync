#pragma warning(push)
#pragma warning(disable : 4201)

#include <wrl/client.h>

// Windows Media Foundation.

#include <codecapi.h>
#include <d3d11.h>
#include <d3d9.h>
#include <d3d9caps.h>
#include <d3d9types.h>
#include <dxva.h>
#include <dxva2api.h>
#include <dxvahd.h>
#include <evr.h>
#include <evr9.h>
#include <mfapi.h>
#include <mfcaptureengine.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfmediacapture.h>
#include <mfmediaengine.h>
#include <mfmp2dlna.h>
#include <mfobjects.h>
#include <mfplay.h>
#include <mfreadwrite.h>
#include <mftransform.h>
#include <opmapi.h>
#include <wmcodecdsp.h>
#include <wmcontainer.h>

#include <dvdmedia.h>

// DirectX.

#include <directx/d3dx12.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <d3d12.h>
#include <d3d11on12.h>

#pragma warning(pop)

#include <print>
#include <fstream>
#include <vector>
#include <span>
#include <cassert>
#include <chrono>
#include <algorithm>
#include <ranges>
#include <filesystem>
#include <thread>
#include <condition_variable>
#include <variant>
#include <numeric>
#include <queue>
#include <tuple>
#include <bitset>
#include <memory_resource>

using namespace std::literals;

#include <common/win32/win32.hpp>
#include <common/encoding/encoding.hpp>
#include <common/message_manager/message_manager.hpp>
#include <common/serialiser/serialiser.hpp>
#include <common/map.hpp>
#include <common/rect.hpp>
#include <common/fixed_point.hpp>
#include <common/queue.hpp>
#include <common/connection.hpp>
#include <common/thread.hpp>
#include <common/socket.hpp>
#include <common/synchronisation.hpp>
#include <common/application/config.hpp>

#include "declaration.hpp"