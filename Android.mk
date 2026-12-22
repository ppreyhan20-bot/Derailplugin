LOCAL_PATH := $(call my-dir)
AML_SRC := $(patsubst $(LOCAL_PATH)/%,%,$(wildcard $(LOCAL_PATH)/mod/*.cpp))

include $(CLEAR_VARS)
LOCAL_MODULE := Derail
LOCAL_SRC_FILES := main.cpp $(AML_SRC)
LOCAL_C_INCLUDES := $(LOCAL_PATH)
LOCAL_CFLAGS := -O2 -DAML32
LOCAL_LDLIBS := -llog
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := Palang
LOCAL_SRC_FILES := palang.cpp $(AML_SRC)
LOCAL_C_INCLUDES := $(LOCAL_PATH)
LOCAL_CFLAGS := -O2 -DAML32
LOCAL_LDLIBS := -llog -lOpenSLES
include $(BUILD_SHARED_LIBRARY)
