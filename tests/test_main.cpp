// Test runner: executes every registered TEST and reports a summary.
#include "TestFramework.h"

int main() {
    int passed = 0, failed = 0;
    for (auto& t : testfw::registry()) {
        try {
            t.fn();
            ++passed;
            std::cout << "[PASS] " << t.name << "\n";
        } catch (const testfw::Failure& f) {
            ++failed;
            std::cout << "[FAIL] " << t.name << "\n       " << f.msg << "\n";
        } catch (const std::exception& e) {
            ++failed;
            std::cout << "[FAIL] " << t.name << " (exception: " << e.what() << ")\n";
        }
    }
    std::cout << "\n" << passed << " passed, " << failed << " failed, " << testfw::checks() << " checks\n";
    return failed == 0 ? 0 : 1;
}
