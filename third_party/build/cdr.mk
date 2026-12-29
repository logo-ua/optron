RV := $(SRC)/librevenge
CD := $(SRC)/libcdr
RVS := RVNGBinaryData RVNGProperty RVNGPropertyList RVNGPropertyListVector RVNGString RVNGStringVector RVNGSVGDrawingGenerator RVNGMemoryStream RVNGOLEStream RVNGStreamImplementation RVNGZipStream RVNGDirectoryStream
CDS := CDRCollector CDRContentCollector CDRInternalStream CDROutputElementList CDRParser CDRPath CDRStylesCollector CDRTransforms CDRTypes CMXParser CommonParser libcdr_utils CDRDocument CMXDocument
OBJS := $(addprefix $(B)/cdr/r_,$(addsuffix .o,$(RVS))) $(addprefix $(B)/cdr/c_,$(addsuffix .o,$(CDS)))
FL := -std=c++17 $(OPT) -w -DNDEBUG -D_USE_MATH_DEFINES -DLIBREVENGE_BUILD=1 -DLIBREVENGE_STREAM_BUILD=1 -DLIBREVENGE_GENERATORS_BUILD=1 -DLIBCDR_BUILD=1 -DBOOST_ERROR_CODE_HEADER_ONLY -DBOOST_SYSTEM_NO_DEPRECATED -DBOOST_ALL_NO_LIB -I$(RV)/inc -I$(CD)/inc -I$(P)/include -I/home/claude/boost
all: $(P)/lib/libcdrx.a
$(B)/cdr/r_%.o: $(RV)/src/lib/%.cpp
	@mkdir -p $(B)/cdr
	$(CXX) $(FL) -c $< -o $@
$(B)/cdr/c_%.o: $(CD)/src/lib/%.cpp
	@mkdir -p $(B)/cdr
	$(CXX) $(FL) -c $< -o $@
$(P)/lib/libcdrx.a: $(OBJS)
	rm -f $@; $(AR) rcs $@ $(OBJS)
	cp -r $(RV)/inc/librevenge $(RV)/inc/librevenge-stream $(RV)/inc/librevenge-generators $(CD)/inc/libcdr $(P)/include/
