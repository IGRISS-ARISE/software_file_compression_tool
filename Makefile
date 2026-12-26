CXX      := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra
TARGET   := compressor

ifeq ($(OS),Windows_NT)
    EXE := $(TARGET).exe
    RM  := cmd /C del /Q
else
    EXE := $(TARGET)
    RM  := rm -f
endif

all: $(EXE)

$(EXE): main.cpp core/*.h ds/*.h utils/*.h
	$(CXX) $(CXXFLAGS) main.cpp -o $(EXE)

clean:
	$(RM) $(EXE)

.PHONY: all clean
