#include "background_work.hpp"

#include "importer.hpp"
#include "online_library.hpp"

namespace autochart {

void pauseBackgroundWork() {
    Importer::instance().pause();
    OnlineLibrary::instance().pause();
}

void resumeBackgroundWork() {
    Importer::instance().resume();
    OnlineLibrary::instance().resume();
}

}
