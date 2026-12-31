struct ClassicAudio {
 enum Direction { Off, Listen, Talk } direction=Off;
 void close(){
  if(direction==Off)return;
  i2s_driver_uninstall(direction==Talk?I2S_NUM_0:I2S_NUM_1);
  direction=Off;
  gpio_reset_pin(GPIO_NUM_43);
 }
 bool open(bool capture,unsigned hz,unsigned frames){
  const Direction next=capture?Talk:Listen;
  if(direction==next)return true;
  close();
  if(capture){

   for(auto pin:{GPIO_NUM_41,GPIO_NUM_42}){
    gpio_reset_pin(pin);
    gpio_set_level(pin,0);
    gpio_set_direction(pin,GPIO_MODE_OUTPUT);
   }
  }
  const auto bus=capture?I2S_NUM_0:I2S_NUM_1;
  i2s_config_t c{};
  c.mode=i2s_mode_t(I2S_MODE_MASTER|(capture?(I2S_MODE_RX|I2S_MODE_PDM):I2S_MODE_TX));
  c.sample_rate=hz;c.bits_per_sample=I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format=capture?I2S_CHANNEL_FMT_ONLY_RIGHT:I2S_CHANNEL_FMT_RIGHT_LEFT;
  c.communication_format=capture?I2S_COMM_FORMAT_STAND_PCM_SHORT:I2S_COMM_FORMAT_STAND_I2S;
  c.dma_buf_count=3;c.dma_buf_len=frames;c.tx_desc_auto_clear=!capture;
  i2s_pin_config_t pins{-1,capture?-1:41,43,capture?-1:42,capture?46:-1};
  if(i2s_driver_install(bus,&c,0,nullptr)!=ESP_OK)return false;
  direction=next;

  if((capture&&i2s_set_pdm_rx_down_sample(bus,I2S_PDM_DSR_8S)!=ESP_OK)||
     i2s_set_pin(bus,&pins)!=ESP_OK||(!capture&&i2s_zero_dma_buffer(bus)!=ESP_OK)){
   close();return false;
  }
  return true;
 }
};
