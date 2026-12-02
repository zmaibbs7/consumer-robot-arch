# Motion control mode and TTL lease renewed periodically by middle-platform.
# mode: 0=IDLE, 1=MID_CTRL (teleop/local), 2=NAV_CTRL (algorithm direct cmd_vel)
uint8 MODE_IDLE=0
uint8 MODE_MID_CTRL=1
uint8 MODE_NAV_CTRL=2

std_msgs/Header header
uint8 mode
uint32 lease_seq
uint32 ttl_ms
