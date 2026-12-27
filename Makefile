CXX = g++
CXXFLAGS = -Wall -Wextra -Werror -pedantic -std=c++17
SRC_DIR = src
INC_DIR = include
OBJ_DIR = obj
BIN_DIR = bin
TARGET = $(BIN_DIR)/App

SRCS = $(SRC_DIR)/main.cpp $(SRC_DIR)/lcd.cpp $(SRC_DIR)/input.cpp $(SRC_DIR)/menu.cpp \
       $(SRC_DIR)/st7920display.cpp
OBJS = $(SRCS:$(SRC_DIR)/%.cpp=$(OBJ_DIR)/%.o)
DEPS = $(INC_DIR)/lcd.hpp $(INC_DIR)/input.hpp $(INC_DIR)/menu.hpp \
       $(INC_DIR)/st7920display.hpp

.PHONY: all clean distclean debug release docs test run

all: release

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp $(DEPS) | $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) -I$(INC_DIR) -c $< -o $@

$(TARGET): $(OBJS) | $(BIN_DIR)
	$(CXX) $(OBJS) -o $@

debug: CXXFLAGS += -g -O0 -DDEBUG
debug: clean $(TARGET)

release: CXXFLAGS += -O2
release: clean $(TARGET)

clean:
	rm -f $(OBJ_DIR)/*.o

distclean: clean
	rm -f $(TARGET)
	rm -rf $(BIN_DIR) $(OBJ_DIR)

docs:
	@echo "Documentation available in $(DOCS_DIR)/"

run: $(TARGET)
	sudo ./$(TARGET)

test: | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) -I$(INC_DIR) tests/test.cpp $(SRC_DIR)/menu.cpp -o $(BIN_DIR)/test
	./$(BIN_DIR)/test
