# make: builds lscheck (the compiler of compiler/, on this computer, with the
# names the adapter gives the scripts). ../check.sh runs it on every example.
SRC := ../../compiler/src
CXXFLAGS := -std=c++17 -O1 -w -I$(SRC)
OBJS := $(patsubst $(SRC)/%.cpp,build/%.o,$(wildcard $(SRC)/*.cpp)) build/lscheck.o
lscheck: $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJS)
bindings.inc: $(wildcard ../../adapter/*.cpp) gen_bindings.py
	python3 gen_bindings.py
build/lscheck.o: lscheck.cpp bindings.inc | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/%.o: $(SRC)/%.cpp $(wildcard $(SRC)/*.h) | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
build:
	mkdir -p build
clean:
	rm -rf build lscheck bindings.inc
