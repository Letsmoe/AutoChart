#include "stage_fog.hpp"

#include "main.hpp"

#include "GlobalNamespace/BloomFogEnvironment.hpp"
#include "UnityEngine/Object.hpp"

namespace autochart {
namespace {

using GlobalNamespace::BloomFogEnvironment;
using GlobalNamespace::BloomFogEnvironmentParams;

// True if the number was another one.
bool set(float& number, float value) {
    const bool isNew = number != value;
    number = value;
    return isNew;
}

}

StageFog::StageFog() {
    UnityW<BloomFogEnvironment> environment = UnityEngine::Object::FindAnyObjectByType<BloomFogEnvironment*>();
    if (!environment || !environment->_bloomFog || !environment->_bloomFog->get_defaultForParams()) {
        logger.error("Found no fog on this stage");
        return;
    }
    fog = environment->_bloomFog.ptr();
    usual = fog->get_defaultForParams().ptr();
    changed = UnityEngine::Object::Instantiate<BloomFogEnvironmentParams*>(usual.ptr());
    fog->set_defaultForParams(changed.ptr());
}

StageFog::~StageFog() {
    if (!fog || !changed) {
        return;
    }
    try {
        // Another stage may have brought its own by now.
        if (usual && fog->get_defaultForParams().unsafe_ptr() == changed.ptr()) {
            fog->set_defaultForParams(usual.ptr());
            fog->UpdateShaderParams();
        }
        UnityEngine::Object::Destroy(changed.ptr());
    } catch (const std::exception& failure) {
        logger.error("Could not put the fog back: {}", failure.what());
    }
}

void StageFog::apply(const StageMood& mood) {
    if (!fog || !usual || !changed) {
        return;
    }
    BloomFogEnvironmentParams* params = changed.ptr();
    bool isNew = set(params->attenuation, mood.fogDensity.value_or(usual->attenuation));
    isNew |= set(params->offset, mood.fogOffset.value_or(usual->offset));
    isNew |= set(params->heightFogStartY, mood.fogFloor.value_or(usual->heightFogStartY));
    isNew |= set(params->heightFogHeight, mood.fogHeight.value_or(usual->heightFogHeight));
    if (isNew) {
        fog->UpdateShaderParams();
    }
}

}
