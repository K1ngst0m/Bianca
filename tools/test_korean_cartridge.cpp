// c++ -std=c++20 -Isdk/C tools/test_korean_cartridge.cpp codec/*.o -o test_korean_cartridge
// All text is synthetic. No cartridge needed.
#include "../extras/dialogue.hpp"
#include <cassert>

int main() {
    using namespace extras;
    // The speaker stands before the first colon of the first row.
    auto page = Page::korean("@a@b산쵸: 도련님......\n저기: 보세요!\n@c0@", false);
    assert(page.speaker == U"산초" && page.line == U"도련님…… 저기: 보세요!");
    page = Page::korean("@a@b*: 어서 오세요.\n@c0@", true);
    assert(page.speaker == U"＊" && page.line == U"어서 오세요.");
    page = Page::korean("@a@b조용하다......\n@c0@", true);
    assert(page.speaker.empty() && page.line == U"조용하다……");
    page = Page::korean("@a@b%a001240: 응.\n@c0@", false);
    assert(page.speaker == U"\2" && page.line == U"응.");

    // Both forms of a particle stay until the player knows the name.
    page = Page::korean("@a@b%a000090%F0090%X는%Y은%Z 검을\n들었다.\n@c0@", true);
    assert(page.line == U"\1\x08는\x09은\x0a 검을 들었다.");
    page = Page::korean("@a@b%a000090%F0090%X는%Y은\n%Z검을 들었다.\n@c0@", true);
    assert(page.line == U"\1\x08는\x09은\x0a 검을 들었다.");

    // Names follow the PS2 patch in all text, rewording only applies to the story.
    page = Page::korean("@a@b*: 베네트 씨와 이블이 티조트에.\n@c0@", false);
    assert(page.line == U"베넷 씨와 이부르가 치조트에.");
    page = Page::korean("@a@b*: 테이블 위의 이블 마운틴 지도.\n@c0@", false);
    assert(page.line == U"테이블 위의 에빌마운틴 지도.");
    assert(Page::korean("@a@b*: 엥?\n@c0@", false).line == U"엥?");
    assert(Page::korean("@a@b*: 엥?\n@c0@", true).line == U"응?");
}
