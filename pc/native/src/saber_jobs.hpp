#pragma once

#include "job.hpp"

// The jobs that autochart_pc.h describes under the sabers of the site.
namespace autochart::pc {

JobAnswer searchSabers(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer installSaber(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);

}
