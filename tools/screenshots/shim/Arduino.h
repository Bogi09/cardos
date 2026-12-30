// Quel poco di Arduino che serve per compilare l'interfaccia di CardOS su Linux.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
using std::isnan;
using std::max;
using std::min;
#define constrain(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))

class String : public std::string {
public:
    String() {}
    String(const char* s) : std::string(s ? s : "") {}
    String(const std::string& s) : std::string(s) {}
    explicit String(char c) : std::string(1, c) {}
    explicit String(int v) : std::string(std::to_string(v)) {}
    explicit String(unsigned v) : std::string(std::to_string(v)) {}
    explicit String(long v) : std::string(std::to_string(v)) {}
    explicit String(unsigned long v) : std::string(std::to_string(v)) {}
    explicit String(double v, int nd = 2) { char b[48]; snprintf(b, sizeof b, "%.*f", nd, v); assign(b); }
    bool isEmpty() const { return empty(); }
    String substring(size_t a) const { return a < size() ? String(substr(a)) : String(); }
    String substring(size_t a, size_t b) const { return a < size() && b > a ? String(substr(a, b - a)) : String(); }
    int indexOf(const char* s) const { auto p = find(s); return p == npos ? -1 : (int)p; }
    int indexOf(char c) const { auto p = find(c); return p == npos ? -1 : (int)p; }
    int lastIndexOf(char c) const { auto p = rfind(c); return p == npos ? -1 : (int)p; }
    bool startsWith(const String& s) const { return compare(0, s.size(), s) == 0; }
    bool endsWith(const String& s) const { return size() >= s.size() && compare(size() - s.size(), s.size(), s) == 0; }
    void remove(size_t i) { if (i < size()) erase(i); }
    void remove(size_t i, size_t n) { if (i < size()) erase(i, n); }
    void replace(const String& a, const String& b) {
        for (size_t p = 0; (p = find(a, p)) != npos; p += b.size()) std::string::replace(p, a.size(), b);
    }
    int toInt() const { return atoi(c_str()); }
    void trim() { size_t a = find_first_not_of(" \r\n\t"); if (a == npos) { clear(); return; } *this = String(substr(a, find_last_not_of(" \r\n\t") - a + 1)); }
    String& operator+=(const char* s) { append(s); return *this; }
    String& operator+=(const std::string& s) { append(s); return *this; }
    String& operator+=(char c) { push_back(c); return *this; }
    String& operator+=(int v) { append(std::to_string(v)); return *this; }
};
inline String operator+(const String& a, const String& b) { String r(a); r.append(b); return r; }
inline String operator+(const String& a, const char* b) { String r(a); r.append(b); return r; }
inline String operator+(const char* a, const String& b) { String r(a); r.append(b); return r; }
inline String operator+(const String& a, char b) { String r(a); r.push_back(b); return r; }
inline String operator+(const String& a, int b) { return a + String(b); }
inline String operator+(const String& a, unsigned b) { return a + String(b); }

uint32_t millis();
inline void delay(uint32_t) {}
bool getLocalTime(struct tm* t, uint32_t ms = 0);
struct EspShim { uint32_t getFreeHeap() { return 182 * 1024; } void restart() {} };
extern EspShim ESP;
