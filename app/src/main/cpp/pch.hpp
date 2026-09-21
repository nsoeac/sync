#pragma once

#include <android/asset_manager_jni.h>
#include <android/log.h>
#include <media/NdkMediaCodecStore.h>

#include <net/if.h>
#include <arpa/inet.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/timerfd.h>
#include <linux/in.h>
#include <netdb.h>
#include <semaphore.h>
#include <unistd.h>
#include <ifaddrs.h>
#include <byteswap.h>

#include <jni.h>

#include <thread>
#include <format>
#include <chrono>
#include <string>
#include <span>
#include <vector>
#include <algorithm>
#include <bit>
#include <numeric>
#include <cassert>