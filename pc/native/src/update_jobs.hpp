#pragma once

#include "job.hpp"

// The jobs that autochart_pc.h describes under updates.
namespace autochart::pc {

JobAnswer lookForUpdate(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer installUpdate(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);

}
