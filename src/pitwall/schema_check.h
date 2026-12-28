#pragma once

#include <string>

#include <yyjson.h>

namespace gubbins::pitwall {

/// What is wrong with `value` by `schema`, as one sentence that names the place, or empty where nothing is. It knows the
/// part of JSON Schema that the tools' definitions use: `type`, `enum`, `minimum`, `maximum`, `properties`, `required`,
/// `additionalProperties: false`, `items`, `minItems` and `maxItems`. So a tool's definition is the one place that says
/// what the tool takes.
std::string schema_fault(yyjson_val *schema, yyjson_val *value, const std::string &place = {});

} // namespace gubbins::pitwall
