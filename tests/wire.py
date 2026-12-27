"""Model a BU26154 slave on GPIO3.24/25, using the actual ARM I2C code."""
from codec import profile

SCL, SDA = 1 << 24, 1 << 25

class Wire:
    def __init__(self):
        self.pins = SCL | SDA
        self.slave_low = False
        self.packet = None
        self.bank = 0
        self.regs = {**profile, (0,0x60):0x80, (0,0x26):0x17}
        self.trace = []

    def sample(self):
        return self.pins & (~SDA if self.slave_low else -1)

    def change(self, mask, release):
        old = self.pins
        self.pins = old | mask if release else old & ~mask
        if self.pins & old & SCL and (old ^ self.pins) & SDA:
            if not self.pins & SDA:  # START / repeated START
                if self.packet is not None:
                    assert len(self.packet)==2 and self.packet[0]==0x34
                    assert not self.packet[1]&1
                    self.index = self.packet[1]
                self.packet = []
                self.bit = self.byte = 0
            else:  # STOP
                if self.packet[0]==0x34:
                    addr, index, value = self.packet
                    assert index&1
                    reg=index&~1
                    self.trace.append((self.bank,reg,value))
                    if reg==0x1c:
                        self.bank=value
                    else:
                        self.regs[self.bank,reg]=value
                else:
                    assert self.packet==[0x35,self.data]
                self.packet = None
        if not self.pins&SCL:
            self.slave_low=False
        elif not old&SCL and self.packet is not None:
            reading = self.packet==[0x35]
            if self.bit==8:
                assert self.pins&SDA  # host releases for ACK or sends final NACK
                self.slave_low=not reading
                if not self.packet:
                    assert self.byte in (0x34,0x35)
                    if self.byte==0x35:
                        self.data=self.bank if self.index==0x1c else self.regs.get((self.bank,self.index),0)
                self.packet.append(self.byte)
                self.bit=self.byte=0
            else:
                if reading:
                    assert self.pins&SDA
                    self.slave_low=not self.data & (128>>self.bit)
                self.byte=self.byte*2+int(bool(self.sample()&SDA))
                self.bit+=1
