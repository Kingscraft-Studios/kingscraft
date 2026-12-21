#pragma once

#include <vector>

namespace kc::engine {

    class Block;

    class UiBlockIconRenderer {
    public:
        static std::vector<unsigned char> render(const Block& block, int size);
    };

} // namespace kc::engine