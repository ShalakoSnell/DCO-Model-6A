# Engine tests and the offline demo render, without the app.
#   make test   -> runs the engine tests
#   make demo   -> renders demo.wav (every preset) and prints a CPU benchmark
#   make bench  -> CPU benchmark: typical, worst case and idle, Basic, Eco and Real
#   make app    -> builds and launches the Mac app (same as: swift run -c release DCOModel6A)

CXX ?= clang++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -ISources/SynthCore/include
ENGINE = Sources/SynthCore/engine/Synth.cpp Sources/SynthCore/dcoc.cpp

build:
	mkdir -p build

test: build
	$(CXX) $(CXXFLAGS) -o build/engine_tests tests/engine_tests.cpp $(ENGINE)
	./build/engine_tests

demo: build
	$(CXX) $(CXXFLAGS) -o build/render_demo tools/render_demo.cpp $(ENGINE)
	./build/render_demo demo.wav

bench: build
	$(CXX) $(CXXFLAGS) -O3 -o build/bench tools/bench.cpp Sources/SynthCore/engine/Synth.cpp
	./build/bench

app:
	swift run -c release DCOModel6A

.PHONY: test demo bench app
