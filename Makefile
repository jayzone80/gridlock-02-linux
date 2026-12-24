ifeq ($(origin CXX),default)
  CXX := clang++
endif
CXXFLAGS ?= -std=c++17 -O2

UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
  LDFLAGS := -framework Cocoa -framework OpenGL -framework CoreText -framework CoreGraphics -framework AudioToolbox
else
  PKGS := sdl2 epoxy cairo freetype2 fontconfig
  CXXFLAGS += $(shell pkg-config --cflags $(PKGS))
  LDFLAGS := $(shell pkg-config --libs $(PKGS)) -lpthread -ldl -lm
endif

TARGET := gridlock

all: $(TARGET)

$(TARGET): gridlock.cpp linux_compat.h
	$(CXX) $(CXXFLAGS) gridlock.cpp -o $(TARGET) $(LDFLAGS)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: all run clean
