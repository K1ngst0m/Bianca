#pragma once
#include <algorithm>
#include <string>
#include <string_view>

// The Korean patch of the Japanese cartridge keeps every table and message ID.
// Its text is UTF-8, names a speaker before a colon and picks the particle
// after a name with a pair such as %F0090%X...%Y...%Z.
namespace extras::korean {
struct Word {
    std::string_view from, to;
};
// Use the spelling of the Korean PS2 patch, so that a person or place has one
// name in both texts. Longer rows first where the particle also changes.
inline constexpr Word names[] = {
    {"산쵸", "산초"}, {"루드먼", "루드만"}, {"쟈미", "자미"}, {"콜린즈", "콜린스"}, {"베네트", "베넷"},
    {"델", "데일"}, {"프온", "푸온"}, {"리리아", "릴리아"}, {"이넛이야", "이나츠야"}, {"이넛", "이나츠"},
    {"풋쿨은", "푸크루는"}, {"풋쿨", "푸크루"}, {"테이블", "테이\x01"}, {"이블 마운틴", "에빌마운틴"},
    {"이블은", "이부르는"},
    {"이블이", "이부르가"}, {"이블을", "이부르를"}, {"이블", "이부르"}, {"테이\x01", "테이블"},
    {"%a001400", "주머니"}, {"그랑바니아", "그란바니아"}, {"포트세르미", "포트셀미"}, {"티조트", "치조트"}, {"레눌은", "레누르는"},
    {"레눌", "레누르"}, {"팔푼테", "파르푼테"},
    // Slips of the pen in a few speaker names.
    {"데브라", "데보라"}, {"데볼라", "데보라"}, {"비안카", "비앙카"}, {"베앙카", "비앙카"},
};
// The PS2 patch has 1,245 syllables. Reword the story pages which need others.
// Party chat uses the companion font and keeps the original wording.
inline constexpr Word words[] = {
    {"짠", "딴"}, {"쯧쯧", "어휴"}, {"잽싸게", "재빨리"}, {"곯아떨어졌네", "잠들어 버렸네"},
    {"엥", "응"}, {"때려눕혀", "쓰러뜨려"}, {"긍정적", "낙관적"}, {"쩨쩨한", "인색한"},
    {"가난뱅이가", "가난한 사람이"}, {"살갗이", "피부가"}, {"뿅뿅", "통통"}, {"쏙쏙", "팍팍"},
    {"쏙", "꼭"}, {"그깟", "그따위"}, {"넙죽", "순순히"}, {"엎드릴", "무릎 꿇을"},
    {"쌤통이다", "고소하다"}, {"주정뱅이들", "술꾼들"}, {"주정뱅이가", "술꾼이"}, {"켁", "콜록"},
    {"설렐", "들뜰"}, {"굽 높은 구두랑", "하이힐이랑"}, {"굼벵이들", "녀석들"}, {"반딧불", "반디불"},
    {"어쩜", "어쩌면"}, {"뚜렷이", "똑똑히"}, {"밸 지경", "옮을 지경"}, {"견뎌내야", "참아내야"},
    {"낚이지", "속지"}, {"헤맬", "길 잃을"}, {"견뎠나", "버텼나"}, {"앓던 이였", "골칫거리였"},
    {"장밋빛", "장미빛"}, {"뺏은", "빼앗은"}, {"겨뤘었", "겨루었"}, {"홋", "호"}, {"핫", "하"},
    {"일힐 순", "입힐 순"},
};

// Tokens 8, 9 and 10 surround the two forms of a particle. The player keeps
// the first after a vowel and the second after a final consonant.
enum Particle : char32_t { afterVowel = 8, afterConsonant, afterName };
inline std::u32string compose(std::u32string_view in) {
    std::u32string out;
    for (size_t i = 0; i < in.size(); ++i) {
        const auto rest = in.substr(i);
        if (rest.starts_with(U"%F") && rest.size() > 8 && rest.substr(6, 2) == U"%X") {
            const auto middle = rest.find(U"%Y", 8), end = rest.find(U"%Z", 8);
            if (middle != rest.npos && end != rest.npos && middle < end) {
                out += char32_t(afterVowel);
                out += rest.substr(8, middle - 8);
                out += char32_t(afterConsonant);
                auto second = rest.substr(middle + 2, end - middle - 2);
                // One particle carries the line break of its page.
                const bool space = second.ends_with(U' ');
                out += second.substr(0, second.size() - space);
                out += char32_t(afterName);
                if (space && (end + 2 >= rest.size() || rest[end + 2] != U' '))
                    out += U' ';
                i += end + 1;
                continue;
            }
        }
        // The PS2 patch writes an ellipsis instead of a row of full stops.
        if (rest.starts_with(U"..")) {
            const auto end = std::min(rest.find_first_not_of(U'.'), rest.size());
            out += end < 5 ? U"\u2026" : U"\u2026\u2026";
            i += end - 1;
            continue;
        }
        out += in[i];
    }
    return out;
}
} // namespace extras::korean
