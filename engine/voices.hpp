#pragma once
#include "line.hpp"
#include <map>

namespace bianca {
// Learn the printed names from the same local edition as the active script.
// A key describes a credit, which can refer to a role shared by many actors.
// Extra examples cover alternate spellings and costume-specific encounters.
class Voices {
    struct Example {
        std::string_view key, scene;
        unsigned message;
    };
    static constexpr Example examples[]{{"bianca", "ma1f1", 213},
                                        {"bianca", "dif5b", 509286},
                                        {"flora", "saout", 90},
                                        {"flora", "dif5b", 509291},
                                        {"sancho", "maout1", 195},
                                        {"sancho", "dif5b", 509306},
                                        {"sancho", "dob5", 525616},
                                        {"pippin", "cdf1a", 14634},
                                        {"pippin", "dif5b", 509308},
                                        {"henry", "cbf2a", 1512},
                                        {"father", "cdf3b", 1},
                                        {"bella", "ma1b1", 794},
                                        {"bella", "ma1f1", 500452},
                                        {"captain", "snf1b", 19},
                                        {"ludman", "saout", 86},
                                        {"chancellor", "cbf3", 3957},
                                        {"clarice", "mey1f1b", 4772},
                                        {"cloud", "sgout", 14899},
                                        {"collins", "cbf4", 17889},
                                        {"dale", "cbf2a", 1510},
                                        {"doris", "cdout", 10414},
                                        {"duncan", "mbyf1", 517},
                                        {"elder", "mfm3f1", 5049},
                                        {"eric", "caout1", 1974},
                                        {"feene", "mdc1f1", 21611},
                                        {"gema", "xaf1a", 1768},
                                        {"gigio", "sgout", 14855},
                                        {"grace", "mdc1f1", 21619},
                                        {"oracle", "mdm4f1", 2981},
                                        {"skyResident", "cef3f5b", 23538},
                                        {"husband", "sgout", 14857},
                                        {"inette", "mdm5b1", 3161},
                                        {"isis", "ccf1a", 8992},
                                        {"joshua", "xbb1d", 2412},
                                        {"juan", "mdc1f1", 3059},
                                        {"king", "cbf3", 1472},
                                        {"lillian", "mhout", 6119},
                                        {"lilliana", "mdc1f1", 3056},
                                        {"luida", "cdf1a", 23963},
                                        {"luna", "mck1f1", 20169},
                                        {"maria", "xbb1c", 2318},
                                        {"martha", "cdf4", 17014},
                                        {"matisse", "mkm1", 26277},
                                        {"medalKing", "sif1", 9538},
                                        {"mimi", "xdf1a", 999129},
                                        {"mother", "mdc1f1", 21615},
                                        {"spookz", "xdout", 999005},
                                        {"ned", "sjout", 9706},
                                        {"nora", "mey1f1b", 24668},
                                        {"nun", "cdm3f1", 10488},
                                        {"ojiron", "cdf3b", 10551},
                                        {"poppin", "cdf2a", 10769},
                                        {"powan", "mcout2", 905},
                                        {"priest", "mhk1b", 7739},
                                        {"puon", "sff1b1", 21177},
                                        {"pusan", "dkb4a", 17569},
                                        {"queen", "cbf2a", 1505},
                                        {"queen", "cff1", 20319},
                                        {"queenMother", "cbf4", 4279},
                                        {"snowQueen", "dcout", 1081},
                                        {"soldier", "xbb1b", 2264},
                                        {"soldier", "cdf2a", 11397},
                                        {"sophia", "caf5", 1954},
                                        {"susan", "mhm2f1", 20876},
                                        {"tark", "svb6", 26104},
                                        {"wife", "sgout", 14854},
                                        {"youngerBrother", "tbf10c", 11957},
                                        {"zaile", "dbb1", 1042},
                                        {"andy", "mhm1f1", 6201},
                                        {"bennett", "mgmf1", 5375}};
    std::string language;
    std::map<std::string, std::string_view, std::less<>> names;

  public:
    explicit Voices(std::string_view editionLanguage) : language(editionLanguage) {}
    // Feed first pages from the verified local library before using lookup.
    // A duplicate spelling with conflicting credits stays unresolved.
    void learn(std::string_view scene, unsigned message, std::string_view page) {
        for (auto &x : examples) {
            if (x.message != message || x.scene != scene)
                continue;
            auto header = SpeakerHeader::parse(page, language);
            if (header.label.empty())
                return;
            auto [at, newEntry] = names.try_emplace(std::string(header.label), x.key);
            if (!newEntry && at->second != x.key)
                at->second = {};
            return;
        }
    }
    std::string_view lookup(const SpeakerHeader &header) const {
        using Token = SpeakerHeader::Token;
        switch (header.token) {
        case Token::twins:
            return "twins";
        case Token::hero:
            return "hero";
        case Token::son:
            return "son";
        case Token::daughter:
            return "daughter";
        case Token::spouse:
            return "spouse";
        case Token::sabrecat:
            return "sabrecat";
        default:
            break;
        }
        if (auto i = names.find(header.label); i != names.end())
            return i->second;
        return {};
    }
    std::string_view credit(const Session &s, const Line &line) const {
        if (line.session != &s || s.language() != language || !line.stamp.generation ||
            line.stamp != s.view().stamp || line.key.source != Source::scenario)
            return {};
        return lookup(SpeakerHeader::read(line.script, language, s.view().map, line.key));
    }
};
} // namespace bianca
