include /dev/null
SRCS := $(shell cd $(SRC)/libraw && find src -name '*.cpp' ! -name '*_ph.cpp' ! -name 'dngsdk_glue.cpp' ! -name 'rawspeed_glue.cpp' ! -path 'src/write/apply_profile.cpp.x')
OBJS := $(patsubst %.cpp,$(B)/raw/%.o,$(SRCS))
all: $(P)/lib/libraw.a
$(B)/raw/%.o: $(SRC)/libraw/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) -std=c++14 $(OPT) -w -DNDEBUG -DUSE_JPEG -DUSE_JPEG8 -DUSE_ZLIB -DLIBRAW_NODLL -D_USE_MATH_DEFINES -DNO_JASPER -DNO_LCMS -I$(SRC)/libraw -I$(P)/include -c $< -o $@
$(P)/lib/libraw.a: $(OBJS)
	rm -f $@; $(AR) rcs $@ $(OBJS)
	rm -rf $(P)/include/libraw; cp -r $(SRC)/libraw/libraw $(P)/include/
