#pragma once

#include <common/ndk/ndk.hpp>
#include <common/message_manager/message_manager.hpp>
#include <common/serialiser/serialiser.hpp>
#include <common/thread.hpp>

#include <android/asset_manager_jni.h>
#include <media/NdkMediaCodecStore.h>

#include <arpa/inet.h>
#include <dirent.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/stat.h>

#include <string>
#include <span>
#include <format>
#include <exception>
#include <algorithm>
#include <vector>
#include <thread>
#include <cassert>

#include <common/connection.hpp>
#include <common/synchronisation.hpp>
#include <common/socket.hpp>
#include <common/application/config.hpp>