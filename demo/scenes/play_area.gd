extends Node2D

const PLAY_AREA_WIDTH := 1000
const PLAY_AREA_HEIGHT := 620

@onready var sprites = $Sprites

var play_area_width := 1000


func _process(delta):
	update_touchpad_input()
	$ColorRect/TestSprite.position = get_global_mouse_position()

func update_touchpad_input():
	for i in range(sprites.get_child_count()):
		var sprite = sprites.get_child(i)
		var touch_pos = Vector2(-1.0, -1.0)
		#if Input.mouse_mode != Input.MOUSE_MODE_VISIBLE:
			#touch_pos = PrecisionTouchpad.get_touch_position(i)
		touch_pos = PrecisionTouchpad.get_touch_position(i)
		if touch_pos != null and touch_pos.x > 0:
			sprite.show()
			sprite.position = touch_pos * Vector2(PLAY_AREA_WIDTH, PLAY_AREA_HEIGHT)
		else:
			sprite.hide()
