.PHONY: all clean config ctlint doc dudect firmware flash test mpota

test:
	node config/test.js

ctlint:
	node config/ctlint.js

dudect:
	@mkdir -p build-ci-host
	gcc -std=c99 -Wall -Wextra -Werror -O2 -Icommon/test -Icommon common/crypto/ct/test/dudect.c -o build-ci-host/dudect -lm
	./build-ci-host/dudect

MPOTA_CFLAGS = -std=c99 -Wall -Wextra -Werror -O2 -DMP_OTA_HOST -Icommon/test -Icommon
ifneq ($(wildcard build/include/autoconf.h),)
MPOTA_CFLAGS := -Ibuild/include $(MPOTA_CFLAGS)
else
MPOTA_CFLAGS += -DMP_OTA_SIGN=1 -DMP_OTA_SIGN_PQ=0 -DMP_OTA_CIPHER=1 -DMP_OTA_VERSION=1
endif

MPOTA_SRC = bin/mpota/mpota.c bin/mpota/generate.c bin/mpota/verify.c bin/mpota/trust.c bin/mpota/elf.c bin/mpota/keys.c bin/mpota/crypto_host.c \
	common/ota/suite.c common/ota/hash.c common/ota/sign.c common/ota/aead.c common/ota/envelope.c common/ota/ota.c

mpota:
	@mkdir -p bin/mpota
	gcc $(MPOTA_CFLAGS) $(MPOTA_SRC) -o bin/mpota/mpota -lm

firmware:
	node config/ci.js

all: build/Makefile
	$(MAKE) -C build

flash: build/Makefile
	$(MAKE) -C build flash

clean:
	@if [ -f build/Makefile ]; then $(MAKE) -C build clean; fi

build/Makefile:
	@echo "No build/Makefile. Run make config and press Write build/." >&2; exit 1

config:
	cd config && npm ci && npm start

doc:
	doxygen > docs/doxylog.log; \
	cp ./docs/conf/Makefile ./docs/latex/; \
	cp ./docs/conf/pdflatex.input ./docs/latex/; \
	cp ./docs/conf/refman.tex ./docs/latex/; \
	cd ./docs/latex/; \
	make; \
	rm refman.pdf; \
	make; \
	cp refman.pdf ../referencesManual.pdf

#all:
#    cd $(PROJECT_PATH)/doc; \
#    $(DOXYGEN_PATH)/doxygen Doxyfile > doxylog.log; \
#    cp $(PROJECT_PATH)/doc/conf/Makefile $(PROJECT_PATH)/doc/latex/Makefile; \
#    cp $(PROJECT_PATH)/doc/conf/pdflatex.input $(PROJECT_PATH)/doc/latex/pdflatex.input; \
#    cd $(PROJECT_PATH)/doc/latex; \
#    $(DOXYGEN_MAKE_PATH)/make; \
#    $(RM) refman.pdf; \
#    $(DOXYGEN_MAKE_PATH)/make; \
#    cp $(PROJECT_PATH)/doc/latex/refman.pdf $(PROJECT_PATH)/doc/$(DOCNAME).pdf

#clean:
#    $(RM) $(PROJECT_PATH)/doc/html/*.*; \
#    $(RM) $(PROJECT_PATH)/doc/latex/*.*


.PHONY: cttaint
cttaint:
	node config/cttaint.js
