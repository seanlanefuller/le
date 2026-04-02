CC = gcc
CFLAGS = -Wall -O2
LIBS = -lncurses

all: le

test: test_le.c le.c
	$(CC) $(CFLAGS) test_le.c -o test_le $(LIBS)
	./test_le

le: le.c
	$(CC) $(CFLAGS) le.c -o le $(LIBS)

integration_test: integration_test.c le.c
	$(CC) $(CFLAGS) integration_test.c -o integration_test $(LIBS)
	./integration_test

clean:
	rm -f le test_le integration_test
