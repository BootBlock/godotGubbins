shader_type spatial;
#include "waves.gdshaderinc"
uniform float strength = 1.0;

void fragment() {
	ALBEDO = vec3(raised(strength));
}
