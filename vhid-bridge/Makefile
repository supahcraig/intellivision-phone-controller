# Builds vhid-bridge against the Karabiner-DriverKit-VirtualHIDDevice client headers.
# The client protocol version must match the installed driver/daemon, so pin the same release.
KDK_VERSION := v9.0.0
KDK := ../vendor/kdk

vhid-bridge: main.cpp arp.o
	clang++ -std=c++2b -O2 -isystem $(KDK)/vendor/vendor/include -isystem $(KDK)/include main.cpp arp.o -framework Foundation -o $@

arp.o: | $(KDK)
	clang -c -fno-objc-arc -Wall -I $(KDK)/vendor/vendor/include $(KDK)/vendor/vendor/src/pqrs/osx/autorelease_pool/PQRSOSXAutoreleasePoolImpl.m -o $@

$(KDK):
	git clone --depth 1 --branch $(KDK_VERSION) https://github.com/pqrs-org/Karabiner-DriverKit-VirtualHIDDevice.git $(KDK)

clean:
	rm -f vhid-bridge arp.o

.PHONY: clean
