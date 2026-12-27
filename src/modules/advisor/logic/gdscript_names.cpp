#include "modules/advisor/logic/gdscript_names.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace gubbins::advisor {

namespace {

// The names of Godot 4.8's API file (godot-cpp's `extension_api-4-8.json`), sorted so a look-up is a binary search.

/// `builtin_classes`, less the numbers.
constexpr std::array<std::string_view, 34> VALUE_TYPES{
	"AABB", "Array", "Basis", "Callable", "Color", "Dictionary", "NodePath", "PackedByteArray", "PackedColorArray",
	"PackedFloat32Array", "PackedFloat64Array", "PackedInt32Array", "PackedInt64Array", "PackedStringArray",
	"PackedVector2Array", "PackedVector3Array", "PackedVector4Array", "Plane", "Projection", "Quaternion", "RID",
	"Rect2", "Rect2i", "Signal", "String", "StringName", "Transform2D", "Transform3D", "Vector2", "Vector2i",
	"Vector3", "Vector3i", "Vector4", "Vector4i",
};
static_assert(std::is_sorted(VALUE_TYPES.begin(), VALUE_TYPES.end()));

/// The methods of `VALUE_TYPES` that no engine class has, and those of the shared names that scripts call on values far
/// more than on objects (`size`, `has`, `get`, `clear` and the like).
constexpr std::array<std::string_view, 394> VALUE_METHODS{
	"abs", "affine_inverse", "all", "angle", "angle_to", "angle_to_point", "any", "append", "append_array",
	"aspect", "assign", "back", "basis_xform", "basis_xform_inv", "begins_with", "bezier_derivative",
	"bezier_interpolate", "bigrams", "bin_to_int", "bind", "bindv", "blend", "bounce", "bsearch", "bsearch_custom",
	"bswap16", "bswap32", "bswap64", "c_escape", "c_unescape", "call", "callv", "capitalize", "casecmp_to", "ceil",
	"chr", "clamp", "clampf", "clampi", "clear", "contains", "containsn", "count", "countn",
	"create_depth_correction", "create_fit_aabb", "create_for_hmd", "create_frustum", "create_frustum_aspect",
	"create_light_atlas_rect", "create_orthogonal", "create_orthogonal_aspect", "create_perspective",
	"create_perspective_hmd", "cross", "cubic_interpolate", "cubic_interpolate_in_time", "darkened",
	"decode_double", "decode_float", "decode_half", "decode_s16", "decode_s32", "decode_s64", "decode_s8",
	"decode_u16", "decode_u32", "decode_u64", "decode_u8", "decode_var", "decode_var_size", "decompress_dynamic",
	"dedent", "determinant", "direction_to", "distance_squared_to", "distance_to", "dot", "duplicate", "emit",
	"encloses", "encode_double", "encode_float", "encode_half", "encode_s16", "encode_s32", "encode_s64",
	"encode_s8", "encode_u16", "encode_u32", "encode_u64", "encode_u8", "encode_var", "ends_with", "erase", "exp",
	"filecasecmp_to", "filenocasecmp_to", "fill", "filter", "find", "find_custom", "find_key", "findn", "flipped_y",
	"floor", "format", "from_angle", "from_euler", "from_hsv", "from_ok_hsl", "from_rgba8", "from_rgbe9995",
	"from_scale", "from_string", "front", "get", "get_area", "get_argument_count", "get_as_property_path",
	"get_aspect", "get_base_dir", "get_basename", "get_bound_arguments", "get_bound_arguments_count", "get_center",
	"get_concatenated_names", "get_concatenated_subnames", "get_connections", "get_endpoint", "get_euler",
	"get_extension", "get_far_plane_half_extents", "get_file", "get_fovy", "get_lod_multiplier", "get_longest_axis",
	"get_longest_axis_index", "get_longest_axis_size", "get_luminance", "get_method", "get_name_count",
	"get_object", "get_or_add", "get_origin", "get_pixels_per_meter", "get_projection_plane",
	"get_rotation_quaternion", "get_shortest_axis", "get_shortest_axis_index", "get_shortest_axis_size",
	"get_slice", "get_slice_count", "get_slicec", "get_string_from_ascii", "get_string_from_multibyte_char",
	"get_string_from_utf16", "get_string_from_utf32", "get_string_from_utf8", "get_string_from_wchar",
	"get_subname", "get_subname_count", "get_support", "get_typed_builtin", "get_typed_class_name",
	"get_typed_key_builtin", "get_typed_key_class_name", "get_typed_key_script", "get_typed_script",
	"get_typed_value_builtin", "get_typed_value_class_name", "get_typed_value_script",
	"get_unbound_arguments_count", "get_viewport_half_extents", "get_z_far", "get_z_near", "grow",
	"grow_individual", "grow_side", "has", "has_all", "has_area", "has_encoded_var", "has_point", "has_surface",
	"has_volume", "hash", "hex", "hex64", "hex_decode", "hex_encode", "hex_to_int", "html", "html_is_valid",
	"humanize_size", "indent", "insert", "interpolate_with", "intersect_3", "intersection", "intersects",
	"intersects_plane", "intersects_segment", "inverse", "inverted", "is_absolute", "is_absolute_path",
	"is_conformal", "is_custom", "is_empty", "is_equal_approx", "is_finite", "is_normalized", "is_null",
	"is_orthogonal", "is_orthonormal", "is_point_over", "is_read_only", "is_relative_path", "is_same_typed",
	"is_same_typed_key", "is_same_typed_value", "is_standard", "is_subsequence_of", "is_subsequence_ofn",
	"is_typed", "is_typed_key", "is_typed_value", "is_valid_ascii_identifier", "is_valid_filename",
	"is_valid_float", "is_valid_hex_number", "is_valid_html_color", "is_valid_int", "is_valid_ip_address",
	"is_valid_unicode_identifier", "is_zero_approx", "jitter_offseted", "join", "json_escape", "keys", "left",
	"length", "length_squared", "lerp", "lightened", "limit_length", "log", "looking_at", "lpad", "lstrip",
	"make_read_only", "map", "match", "matchn", "max", "max_axis_index", "maxf", "maxi", "md5_buffer", "md5_text",
	"merge", "merged", "min", "min_axis_index", "minf", "mini", "move_toward", "naturalcasecmp_to",
	"naturalnocasecmp_to", "nocasecmp_to", "normalized", "num", "num_int64", "num_scientific", "num_uint64",
	"octahedron_decode", "octahedron_encode", "orthogonal", "orthonormalized", "outer", "pad_decimals", "pad_zeros",
	"path_join", "perspective_znear_adjusted", "pick_random", "pop_at", "pop_back", "pop_front", "posmod",
	"posmodv", "project", "push_back", "push_front", "recursive_equal", "reduce", "reflect", "remove_at",
	"remove_char", "remove_chars", "repeat", "replace", "replace_char", "replace_chars", "replacen", "resize",
	"reverse", "rfind", "rfind_custom", "rfindn", "right", "rotated", "rotated_local", "round", "rpad", "rsplit",
	"rstrip", "scaled", "scaled_local", "set", "sha1_buffer", "sha1_text", "sha256_buffer", "sha256_text",
	"shuffle", "sign", "signed_angle_to", "similarity", "simplify_path", "size", "slerp", "slerpni", "slice",
	"slide", "snapped", "snappedf", "snappedi", "sort", "sort_custom", "spherical_cubic_interpolate",
	"spherical_cubic_interpolate_in_time", "split", "split_floats", "strip_edges", "strip_escapes", "substr",
	"tdotx", "tdoty", "tdotz", "to_abgr32", "to_abgr64", "to_argb32", "to_argb64", "to_ascii_buffer",
	"to_byte_array", "to_camel_case", "to_color_array", "to_float", "to_float32_array", "to_float64_array",
	"to_html", "to_int", "to_int32_array", "to_int64_array", "to_kebab_case", "to_lower",
	"to_multibyte_char_buffer", "to_pascal_case", "to_rgba32", "to_rgba64", "to_snake_case", "to_upper",
	"to_utf16_buffer", "to_utf32_buffer", "to_utf8_buffer", "to_vector2_array", "to_vector3_array",
	"to_vector4_array", "to_wchar_buffer", "translated", "translated_local", "transposed", "trim_prefix",
	"trim_suffix", "unbind", "unicode_at", "uri_decode", "uri_encode", "uri_file_decode", "validate_filename",
	"validate_node_name", "values", "xml_escape", "xml_unescape",
};
static_assert(std::is_sorted(VALUE_METHODS.begin(), VALUE_METHODS.end()));

/// `utility_functions` of the category `math`.
constexpr std::array<std::string_view, 78> MATHS_FUNCTIONS{
	"abs", "absf", "absi", "acos", "acosh", "angle_difference", "asin", "asinh", "atan", "atan2", "atanh",
	"bezier_derivative", "bezier_interpolate", "ceil", "ceilf", "ceili", "clamp", "clampf", "clampi", "cos", "cosh",
	"cubic_interpolate", "cubic_interpolate_angle", "cubic_interpolate_angle_in_time", "cubic_interpolate_in_time",
	"db_to_linear", "deg_to_rad", "ease", "exp", "floor", "floorf", "floori", "fmod", "fposmod", "inverse_lerp",
	"is_equal_approx", "is_finite", "is_inf", "is_nan", "is_zero_approx", "lerp", "lerp_angle", "lerpf",
	"linear_to_db", "log", "max", "maxf", "maxi", "min", "minf", "mini", "move_toward", "nearest_po2", "pingpong",
	"posmod", "pow", "rad_to_deg", "remap", "rotate_toward", "round", "roundf", "roundi", "sign", "signf", "signi",
	"sin", "sinh", "smoothstep", "snapped", "snappedf", "snappedi", "sqrt", "step_decimals", "tan", "tanh", "wrap",
	"wrapf", "wrapi",
};
static_assert(std::is_sorted(MATHS_FUNCTIONS.begin(), MATHS_FUNCTIONS.end()));

/// The other `utility_functions`, and the functions of GDScript itself, less `load`, which reads a file.
constexpr std::array<std::string_view, 51> GENERAL_FUNCTIONS{
	"Color8", "assert", "bytes_to_var", "bytes_to_var_with_objects", "char", "convert", "dict_to_inst",
	"error_string", "get_stack", "hash", "inst_to_dict", "instance_from_id", "is_instance_id_valid",
	"is_instance_of", "is_instance_valid", "is_same", "len", "ord", "preload", "print", "print_debug", "print_rich",
	"print_stack", "print_verbose", "printerr", "printraw", "prints", "printt", "push_error", "push_warning",
	"rand_from_seed", "randf", "randf_range", "randfn", "randi", "randi_range", "randomize", "range",
	"rid_allocate_id", "rid_from_int64", "seed", "str", "str_to_var", "type_convert", "type_exists", "type_string",
	"typeof", "var_to_bytes", "var_to_bytes_with_objects", "var_to_str", "weakref",
};
static_assert(std::is_sorted(GENERAL_FUNCTIONS.begin(), GENERAL_FUNCTIONS.end()));

template <std::size_t Count>
bool has_name(const std::array<std::string_view, Count> &names, std::string_view name) {
	return std::binary_search(names.begin(), names.end(), name);
}

} // namespace

bool is_value_type(std::string_view name) {
	return has_name(VALUE_TYPES, name);
}

bool is_value_method(std::string_view name) {
	return has_name(VALUE_METHODS, name);
}

bool is_maths_function(std::string_view name) {
	return has_name(MATHS_FUNCTIONS, name);
}

bool is_general_function(std::string_view name) {
	return has_name(GENERAL_FUNCTIONS, name);
}

} // namespace gubbins::advisor
