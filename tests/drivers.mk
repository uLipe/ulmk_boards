# SPDX-License-Identifier: MIT
ULMK_USERSPACE_DRIVERS ?= ../../../ulmk_userspace_drivers
CLASSES := $(ULMK_USERSPACE_DRIVERS)/classes
CLASS_INCLUDES := -I$(CLASSES) -I$(ULMK_USERSPACE_DRIVERS)/include
