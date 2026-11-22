#pragma once

#include <KCLink/Connection.hpp>
#include <KCLink/Export.hpp>

#include <string>

namespace kc::link {

    class Client {
    public:
        KCLINK_API Connection connect(const std::string& socketPath) const;
    };

}
