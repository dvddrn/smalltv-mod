#pragma once
#include <map>
#include <string>
struct JsonObject {
  std::map<std::string, double>* values;
  struct Value {
    double* target;
    template <class T> void operator=(T value) {
      *target = double(value);
    }
  };
  Value operator[](const char* key) {
    return {&(*values)[key]};
  }
};
