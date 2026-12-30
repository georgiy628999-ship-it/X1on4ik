LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE    := x1on4ik_inject
LOCAL_SRC_FILES := ../cpp/inject.cpp
LOCAL_LDLIBS    := -llog -ldl
include $(BUILD_SHARED_LIBRARY)
