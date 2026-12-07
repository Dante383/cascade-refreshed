CXXFLAGS += -I..
LDLIBS += ../os_linux.cpp ../os_serial_linux.cpp ../os_serial.cpp
SCRIPTS = dumpser
ifeq "$(findstring noftdi,$(QMAKE_RULES))" ""
CXXFLAGS += $(shell pkg-config --cflags libusb-1.0)
LDLIBS += -lftdi
SCRIPTS += dumpftdi dumpserftdi
endif
all: $(SCRIPTS)
clean:
	rm -f $(SCRIPTS)
iddump.exe: iddump.cpp ../win32hwid.cpp
	i686-pc-mingw32-g++ -static -DVMP_DISABLE -I.. -o iddump.exe iddump.cpp ../win32hwid.cpp -liphlpapi
