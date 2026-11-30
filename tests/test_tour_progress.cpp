// Tour progress (finished/skipped tours + language) round trip and parsing.
// Explicit checks (not assert) so it also fails in Release builds.
#include "ui/tour_progress.hpp"
#include <iostream>

static int failures = 0;
#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "FAILED: " #cond " (line " << __LINE__ << ")\n";      \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

int main() {
    // Empty / garbage input: nothing done, no language chosen.
    TourProgress empty = ParseTourProgress("");
    CHECK(empty.done.empty() && !empty.has_lang);
    TourProgress junk = ParseTourProgress("hello\ndone=\nlang=de\n");
    CHECK(junk.done.empty() && !junk.has_lang);

    // Round trip.
    TourProgress p;
    p.done.insert("sim1");
    p.done.insert("cfg1");
    p.has_lang = true;
    p.english = true;
    TourProgress q = ParseTourProgress(SerializeTourProgress(p));
    CHECK(q.is_done("sim1") && q.is_done("cfg1") && !q.is_done("sim2"));
    CHECK(q.has_lang && q.english);

    // CRLF files and Czech.
    TourProgress r = ParseTourProgress("lang=cs\r\ndone=sim1\r\n");
    CHECK(r.has_lang && !r.english && r.is_done("sim1"));

    // Default language from the locale.
    CHECK(!TourDefaultEnglish("cs-CZ"));
    CHECK(!TourDefaultEnglish("cs_CZ.UTF-8"));
    CHECK(TourDefaultEnglish("en-US"));
    CHECK(TourDefaultEnglish(""));

    if (failures == 0)
        std::cout << "test_tour_progress: OK\n";
    return failures == 0 ? 0 : 1;
}
