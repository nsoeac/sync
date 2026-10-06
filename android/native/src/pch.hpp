#pragma once

#include <jni.h>

#include <android/asset_manager_jni.h>
#include <android/log.h>
#include <media/NdkMediaCodecStore.h>

#include <arpa/inet.h>
#include <byteswap.h>
#include <dirent.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <sys/types.h>
#include <unistd.h>

#include <string>
#include <span>
#include <format>
#include <exception>
#include <algorithm>
#include <vector>
#include <thread>
#include <cassert>