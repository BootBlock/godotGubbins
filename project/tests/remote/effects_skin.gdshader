shader_type spatial;

// A relative path, which the engine reads from the folder of this file.
#include "effects_skin.gdshaderinc"

void fragment() {
	ALBEDO = vec3(0.9, 0.6, 0.5);
	SCATTER;
}
