<?php
// Build new store artwork from original, unencrypted PKG icon0.png entries.
// No executable content is extracted, installed, or run.
if (!defined('ABSPATH')) exit;
const PSXP_COVER_BACKUP = 'psxp_store_cover_backups_v1';
const PSXP_COVER_STYLE = 'simple-v1';
const PSXP_COVER_ICON_MAX = 4194304;

function psxp_covers_err($msg) { return new WP_Error('psxp_cover', $msg); }
function psxp_covers_url_allowed($url) {
    if (!psxp_store_https($url)) return false;
    $parts=wp_parse_url($url);
    if(isset($parts['port']) && (int)$parts['port']!==443) return false;
    $host=strtolower($parts['host']);
    return in_array($host,array('github.com','objects.githubusercontent.com','release-assets.githubusercontent.com','github-releases.githubusercontent.com','store.brewology.com','brewology.com','www.brewology.com'),true);
}
// Bounded HTTPS Range GET, including redirects from Github to its asset CDN.
// Never fetch the complete PKG when the server ignores Range.
function psxp_covers_range($url,$start,$length) {
    if($start<0||$length<1||$length>PSXP_COVER_ICON_MAX)return psxp_covers_err('Rango de lectura no válido.');
    $end=$start+$length-1;
    for($hop=0;$hop<=4;$hop++){
        if(!psxp_covers_url_allowed($url))return psxp_covers_err('Servidor de paquetes no admitido; puedes aportar el icono PNG manualmente.');
        $r=wp_safe_remote_get($url,array(
            'timeout'=>9,'redirection'=>0,'reject_unsafe_urls'=>true,
            'limit_response_size'=>$length+1,'decompress'=>false,
            'headers'=>array('Range'=>"bytes=$start-$end",'Accept-Encoding'=>'identity','User-Agent'=>'PSXPloitsStoreCover/1.0'),
        ));
        if(is_wp_error($r))return psxp_covers_err('No se pudo leer el PKG: '.$r->get_error_message());
        $code=wp_remote_retrieve_response_code($r);
        if(in_array($code,array(301,302,303,307,308),true)){
            $target=wp_remote_retrieve_header($r,'location');
            if(!is_string($target)||$target==='')return psxp_covers_err('Redirección sin destino.');
            $url=WP_Http::make_absolute_url($target,$url);
            continue;
        }
        if($code!==206)return psxp_covers_err('El servidor no permite leer solo el icono (HTTP '.$code.'). No se descargó el PKG entero.');
        $range=wp_remote_retrieve_header($r,'content-range');
        $body=wp_remote_retrieve_body($r);
        if(!is_string($range)||!preg_match('/^bytes\s+(\d+)-(\d+)\/(\d+)$/iD',trim($range),$m))
            return psxp_covers_err('Respuesta parcial sin Content-Range válido.');
        $a=(int)$m[1];$b=(int)$m[2];$total=(int)$m[3];
        if($a!==$start||$b<$a||$b>$end||$total<=$b||strlen($body)!==$b-$a+1||$b!==min($end,$total-1))
            return psxp_covers_err('El rango de bytes recibido no coincide con lo solicitado.');
        return array('bytes'=>$body,'total'=>$total);
    }
    return psxp_covers_err('Demasiadas redirecciones.');
}
function psxp_covers_u32($bytes,$offset){return unpack('N',substr($bytes,$offset,4))[1];}
function psxp_covers_png_dimensions($png){
    if(!is_string($png)||strlen($png)<33||strlen($png)>PSXP_COVER_ICON_MAX||substr($png,0,8)!=="\x89PNG\r\n\x1a\n"||substr($png,12,4)!=='IHDR')
        return psxp_covers_err('El icono original no es un PNG válido (máximo 4 MiB).');
    $info=@getimagesizefromstring($png);
    if(!$info||$info[2]!==IMAGETYPE_PNG||$info[0]<1||$info[1]<1||$info[0]>2048||$info[1]>2048)
        return psxp_covers_err('Dimensiones PNG no válidas (máximo 2048 × 2048).');
    return $info;
}
function psxp_covers_extract($item){
    $url=$item['pkg_url'];
    // Read the header and usually the complete entry table in just 64 KiB.
    $prefix=psxp_covers_range($url,0,65536);
    if(is_wp_error($prefix))return $prefix;
    $head=$prefix['bytes'];$total=$prefix['total'];
    if(strlen($head)<0x80||substr($head,0,4)!=="\x7fCNT")return psxp_covers_err('El enlace no devuelve un PKG de PS4.');
    // Check title identity against the SFO/content identity exposed by the PKG header.
    $content=substr($head,0x40,36);
    if(!preg_match('/^[A-Z0-9]{6}-([A-Z]{4}[0-9]{5})_\d{2}-/', $content,$m)||$m[1]!==$item['title_id'])
        return psxp_covers_err('El Title ID de la ficha no coincide con el PKG. Se conserva la portada anterior.');
    $n=psxp_covers_u32($head,0x10);$off=psxp_covers_u32($head,0x18);
    if($n<1||$n>4096||$off<0x20||$off>min($total,67108864)||$n*32>$total-$off)
        return psxp_covers_err('La tabla de entradas del PKG no es válida.');
    if($off+$n*32<=strlen($head))$table=substr($head,$off,$n*32);
    else{
        $t=psxp_covers_range($url,$off,$n*32);
        if(is_wp_error($t))return $t;
        if($t['total']!==$total)return psxp_covers_err('El PKG cambió durante la lectura.');
        $table=$t['bytes'];
    }
    for($i=0;$i<$n;$i++){
        $e=$i*32;
        // Sony package metadata ID 0x1200 is sce_sys/icon0.png.
        if(psxp_covers_u32($table,$e)!==0x1200)continue;
        $pos=psxp_covers_u32($table,$e+16);$size=psxp_covers_u32($table,$e+20);
        if($size<33||$size>PSXP_COVER_ICON_MAX||$pos>$total||$size>$total-$pos)
            return psxp_covers_err('Tamaño o posición del icono no válidos.');
        if($pos+$size<=strlen($head))$icon=substr($head,$pos,$size);
        else{
            $r=psxp_covers_range($url,$pos,$size);
            if(is_wp_error($r))return $r;
            if($r['total']!==$total)return psxp_covers_err('El PKG cambió durante la lectura.');
            $icon=$r['bytes'];
        }
        $info=psxp_covers_png_dimensions($icon);
        if(is_wp_error($info))return $info;
        return $icon;
    }
    return psxp_covers_err('El PKG no expone un icono0.png sin cifrar.');
}

function psxp_covers_gd_ready(){
    return extension_loaded('gd')&&function_exists('imagecreatefromstring')&&function_exists('imagettftext')&&function_exists('imagejpeg')&&is_readable(__DIR__.'/assets/Inter-Bold.ttf');
}
function psxp_covers_rgb($im,$r,$g,$b){return imagecolorallocate($im,max(0,min(255,(int)$r)),max(0,min(255,(int)$g)),max(0,min(255,(int)$b)));}
// Take the dominant colorful hue from the icon, ignoring near-white/gray/transparent pixels.
function psxp_covers_palette($im){
    $w=imagesx($im);$h=imagesy($im);$bins=array_fill(0,12,array(0.0,0.0,0.0,0.0));
    for($y=0;$y<24;$y++)for($x=0;$x<24;$x++){
        $c=imagecolorsforindex($im,imagecolorat($im,min($w-1,(int)(($x+.5)*$w/24)),min($h-1,(int)(($y+.5)*$h/24))));
        if($c['alpha']>64)continue;
        $r=$c['red'];$g=$c['green'];$b=$c['blue'];$max=max($r,$g,$b);$min=min($r,$g,$b);$d=$max-$min;
        if($max<40||$d<27)continue;
        if($max===$r)$hue=60*fmod(($g-$b)/$d,6);
        elseif($max===$g)$hue=60*(($b-$r)/$d+2);
        else $hue=60*(($r-$g)/$d+4);
        if($hue<0)$hue+=360;
        $k=min(11,(int)($hue/30));$weight=$d/255*(.45+$max/255);
        $bins[$k][0]+=$weight;$bins[$k][1]+=$weight*$r;$bins[$k][2]+=$weight*$g;$bins[$k][3]+=$weight*$b;
    }
    $best=$bins[0];foreach($bins as $bin)if($bin[0]>$best[0])$best=$bin;
    if($best[0]<1.0)return array(114,132,161);
    $rgb=array($best[1]/$best[0],$best[2]/$best[0],$best[3]/$best[0]);
    $peak=max($rgb);
    if($peak<175)foreach($rgb as &$v)$v=$v*175/max(1,$peak);
    return $rgb;
}
function psxp_covers_width($font,$pt,$text){
    $b=imagettfbbox($pt,0,$font,$text);
    return $b?max($b[0],$b[2],$b[4],$b[6])-min($b[0],$b[2],$b[4],$b[6]):9999;
}
function psxp_covers_layout($font,$name){
    $name=trim(preg_replace('/\s+/u',' ',$name));
    for($pt=27;$pt>=12;$pt--){
        if(psxp_covers_width($font,$pt,$name)<=580)return array($pt,array($name));
        $words=explode(' ',$name);$best=null;$delta=PHP_INT_MAX;
        for($i=1;$i<count($words);$i++){
            $l=implode(' ',array_slice($words,0,$i));$r=implode(' ',array_slice($words,$i));
            $wl=psxp_covers_width($font,$pt,$l);$wr=psxp_covers_width($font,$pt,$r);
            if(max($wl,$wr)<=580&&abs($wl-$wr)<$delta){$best=array($l,$r);$delta=abs($wl-$wr);}
        }
        if($best)return array($pt,$best);
    }
    // Long unbroken strings: fit a smaller font, preserving the catalog name.
    for($pt=11;$pt>=4;$pt--)if(psxp_covers_width($font,$pt,$name)<=580)return array($pt,array($name));
    return psxp_covers_err('El nombre es demasiado largo para la portada.');
}
function psxp_covers_render($png,$name,$file){
    if(!psxp_covers_gd_ready())return psxp_covers_err('El alojamiento necesita PHP GD con FreeType (compatible con JPEG y PNG).');
    $dim=psxp_covers_png_dimensions($png);if(is_wp_error($dim))return $dim;
    $icon=@imagecreatefromstring($png);
    if(!$icon)return psxp_covers_err('No se pudo decodificar el icono original.');
    $img=imagecreatetruecolor(640,360);
    if(!$img){imagedestroy($icon);return psxp_covers_err('No hay memoria para renderizar la imagen.');}
    imagealphablending($img,true);
    $accent=psxp_covers_palette($icon);
    // New 16:9 canvas; retain the official icon at its true aspect ratio.
    for($y=0;$y<360;$y++){
        $t=$y/359;
        $c=psxp_covers_rgb($img,8+$accent[0]*(.26-.16*$t),12+$accent[1]*(.26-.16*$t),20+$accent[2]*(.26-.16*$t));
        imageline($img,0,$y,639,$y,$c);
    }
    for($k=0;$k<18;$k++){
        $a=127-5;$c=imagecolorallocatealpha($img,(int)$accent[0],(int)$accent[1],(int)$accent[2],$a);
        imagefilledellipse($img,320,124,500-$k*18,330-$k*11,$c);
    }
    $size=210;$scale=min($size/$dim[0],$size/$dim[1]);$iw=max(1,(int)round($dim[0]*$scale));$ih=max(1,(int)round($dim[1]*$scale));
    $ix=(int)((640-$iw)/2);$iy=23+(int)(($size-$ih)/2);
    $shadow=imagecolorallocatealpha($img,0,0,0,48);
    imagefilledrectangle($img,$ix-5,$iy-3,$ix+$iw+5,$iy+$ih+7,$shadow);
    $outline=psxp_covers_rgb($img,62+$accent[0]*.45,62+$accent[1]*.45,62+$accent[2]*.45);
    imagerectangle($img,$ix-2,$iy-2,$ix+$iw+1,$iy+$ih+1,$outline);
    imagecopyresampled($img,$icon,$ix,$iy,0,0,$iw,$ih,$dim[0],$dim[1]);
    imagedestroy($icon);
    // Deliberately only the official icon and the name: no extra text or labels.
    $font=__DIR__.'/assets/Inter-Bold.ttf';$layout=psxp_covers_layout($font,$name);
    if(is_wp_error($layout)){imagedestroy($img);return $layout;}
    list($pt,$lines)=$layout;$gap=(int)ceil($pt*1.38);$baseline=count($lines)===1?305:274;
    $white=psxp_covers_rgb($img,250,251,255);
    $dark=imagecolorallocatealpha($img,0,0,0,50);
    foreach($lines as $line){
        $bb=imagettfbbox($pt,0,$font,$line);$left=min($bb[0],$bb[2],$bb[4],$bb[6]);
        $x=(int)round((640-psxp_covers_width($font,$pt,$line))/2-$left);
        imagettftext($img,$pt,0,$x,$baseline+2,$dark,$font,$line);
        imagettftext($img,$pt,0,$x,$baseline,$white,$font,$line);
        $baseline+=$gap;
    }
    $ok=@imagejpeg($img,$file,87);imagedestroy($img);
    if(!$ok||!is_file($file)||filesize($file)>512*1024)return psxp_covers_err('No se pudo guardar una carátula JPEG de menos de 512 KiB.');
    return true;
}
function psxp_covers_results_url($item,$png){
    $uploads=wp_upload_dir(null,false);
    if(!empty($uploads['error']))return psxp_covers_err('No se puede utilizar el directorio de subidas.');
    $dir=trailingslashit($uploads['basedir']).'psxploits-store-covers';
    if(!wp_mkdir_p($dir)||!is_writable($dir))return psxp_covers_err('No se puede guardar en uploads/psxploits-store-covers.');
    // Filename tied to the exact source icon and catalog name; changes invalidate PS4 cache.
    $filename=strtolower($item['title_id']).'-'.substr(hash('sha256',PSXP_COVER_STYLE."\n".$item['name']."\n".$png),0,16).'.jpg';
    $path=trailingslashit($dir).$filename;
    if(!is_file($path)){
        $tmp=tempnam($dir,'.cover-');
        if($tmp===false)return psxp_covers_err('No se pudo crear archivo temporal.');
        $result=psxp_covers_render($png,$item['name'],$tmp);
        if(is_wp_error($result)){@unlink($tmp);return $result;}
        if(!@rename($tmp,$path)){@unlink($tmp);return psxp_covers_err('No se pudo publicar la imagen.');}
        @chmod($path,0644);
    }
    $url=trailingslashit(set_url_scheme($uploads['baseurl'],'https')).'psxploits-store-covers/'.$filename;
    if(!psxp_store_https($url))return psxp_covers_err('La URL de la imagen no es HTTPS válida.');
    return $url;
}
function psxp_covers_is_ready($url){
    if(!is_string($url)||!preg_match('/\/psxploits-store-covers\/[a-z]{4}[0-9]{5}-[0-9a-f]{16}\.jpg$/D',$url))return false;
    $uploads=wp_upload_dir(null,false);
    return is_file(trailingslashit($uploads['basedir']).'psxploits-store-covers/'.basename($url));
}
function psxp_covers_backup($id,$cover){
    $backup=get_option(PSXP_COVER_BACKUP,array());if(!is_array($backup))$backup=array();
    if(array_key_exists($id,$backup))return true;
    $backup[$id]=$cover;
    return update_option(PSXP_COVER_BACKUP,$backup,false);
}
function psxp_covers_ajax(){
    if(!current_user_can('manage_options'))wp_send_json_error(array('message'=>'Permiso insuficiente.'),403);
    check_ajax_referer('psxp_generate_covers','nonce');
    $id=psxp_store_post('id');$data=psxp_store_get();
    if(!isset($data['items'][$id])||$data['items'][$id]['title_id']==='PSXP00001')wp_send_json_error(array('message'=>'Ficha no encontrada.'),404);
    $item=$data['items'][$id];
    if(psxp_store_post('authorized')!=='yes')wp_send_json_error(array('message'=>'Confirma el permiso para utilizar los iconos.'),400);
    if(!psxp_covers_gd_ready())wp_send_json_error(array('message'=>'El servidor no dispone de PHP GD con FreeType.'),400);
    $manual=isset($_FILES['icon']);
    if($manual){
        $f=$_FILES['icon'];
        if(!isset($f['error'],$f['size'],$f['tmp_name'])||$f['error']!==UPLOAD_ERR_OK||$f['size']<33||$f['size']>PSXP_COVER_ICON_MAX||!is_uploaded_file($f['tmp_name']))
            wp_send_json_error(array('message'=>'Selecciona un icono PNG de hasta 4 MiB.'),400);
        $png=file_get_contents($f['tmp_name'],false,null,0,PSXP_COVER_ICON_MAX+1);
    }else $png=psxp_covers_extract($item);
    if(is_wp_error($png))wp_send_json_error(array('message'=>$png->get_error_message()));
    $url=psxp_covers_results_url($item,$png);unset($png);
    if(is_wp_error($url))wp_send_json_error(array('message'=>$url->get_error_message()));
    $data=psxp_store_get();
    if(!isset($data['items'][$id])||$data['items'][$id]['pkg_url']!==$item['pkg_url']||$data['items'][$id]['name']!==$item['name'])
        wp_send_json_error(array('message'=>'La ficha cambió durante la generación; vuelve a intentarlo.'));
    $old=isset($data['items'][$id]['cover_url'])?$data['items'][$id]['cover_url']:null;
    if($old!==$url){
        if(!psxp_covers_backup($id,$old))wp_send_json_error(array('message'=>'No se pudo guardar la copia de seguridad de la portada anterior.'));
        $data['items'][$id]['cover_url']=$url;
        if(!update_option(PSXP_OPTION,$data,false))wp_send_json_error(array('message'=>'Imagen creada, pero no se pudo actualizar su ficha.'));
    }
    wp_send_json_success(array('url'=>$url,'message'=>'Carátula generada.'));
}
add_action('wp_ajax_psxp_generate_cover','psxp_covers_ajax');

function psxp_covers_restore(){
    if(!current_user_can('manage_options'))wp_send_json_error(array('message'=>'Permiso insuficiente.'),403);
    check_ajax_referer('psxp_generate_covers','nonce');
    $backup=get_option(PSXP_COVER_BACKUP,array());$data=psxp_store_get();$n=0;
    if(is_array($backup))foreach($backup as $id=>$old){
        if(!isset($data['items'][$id])||!psxp_covers_is_ready(isset($data['items'][$id]['cover_url'])?$data['items'][$id]['cover_url']:null))continue;
        if($old!==null&&!psxp_store_https($old))continue;
        $data['items'][$id]['cover_url']=$old;++$n;
    }
    if($n&&!update_option(PSXP_OPTION,$data,false))wp_send_json_error(array('message'=>'No se pudieron restaurar las portadas.'));
    wp_send_json_success(array('message'=>'Portadas anteriores restauradas: '.$n.'. Recarga esta página.'));
}
add_action('wp_ajax_psxp_restore_covers','psxp_covers_restore');

function psxp_covers_download(){
    if(!current_user_can('manage_options'))wp_die('Permiso insuficiente.','',array('response'=>403));
    check_admin_referer('psxp_download_covers');
    if(!class_exists('ZipArchive'))wp_die('El servidor no dispone de ZipArchive. Puedes descargar las imágenes individuales desde el detalle de carátulas.');
    $uploads=wp_upload_dir(null,false);
    $dir=trailingslashit($uploads['basedir']).'psxploits-store-covers';
    $files=array();$total=0;
    foreach(psxp_store_get()['items'] as $item){
        $url=isset($item['cover_url'])?$item['cover_url']:null;
        if(!psxp_covers_is_ready($url))continue;
        $path=$dir.'/'.basename($url);
        $size=filesize($path);
        if($size<1||$size>512*1024)continue;
        $total+=$size;
        if($total>128*1024*1024||count($files)>=512)wp_die('El lote supera el límite de exportación (512 archivos o 128 MiB).');
        $label=sanitize_file_name($item['title_id'].'-'.$item['name']).'.jpg';
        $files[]=array($path,$label);
    }
    if(!$files)wp_die('Todavía no hay carátulas generadas.');
    require_once ABSPATH.'wp-admin/includes/file.php';
    $tmp=wp_tempnam('psxploits-caratulas.zip');
    if(!$tmp)wp_die('No se pudo crear el archivo temporal.');
    $zip=new ZipArchive();
    if($zip->open($tmp,ZipArchive::CREATE|ZipArchive::OVERWRITE)!==true){@unlink($tmp);wp_die('No se pudo abrir el ZIP.');}
    foreach($files as $f){
        if(!$zip->addFile($f[0],$f[1])){$zip->close();@unlink($tmp);wp_die('No se pudo añadir una carátula al ZIP.');}
    }
    if(!$zip->close()){@unlink($tmp);wp_die('No se pudo finalizar el ZIP.');}
    register_shutdown_function(function()use($tmp){@unlink($tmp);});
    nocache_headers();
    header('Content-Type: application/zip');
    header('Content-Disposition: attachment; filename="PSXPloits-Caratulas.zip"');
    header('Content-Length: '.filesize($tmp));
    readfile($tmp);exit;
}
add_action('admin_post_psxp_download_covers','psxp_covers_download');

function psxp_covers_admin($data){
    $rows=array();
    foreach($data['items'] as $id=>$item){
        if($item['title_id']==='PSXP00001')continue;
        $cover=isset($item['cover_url'])?$item['cover_url']:'';
        $rows[]=array('id'=>$id,'name'=>$item['name'],'ready'=>psxp_covers_is_ready($cover),'cover'=>$cover);
    }
    $nonce=wp_create_nonce('psxp_generate_covers');
    echo '<hr><h2>Carátulas automáticas de PSXPloits Store</h2>';
    echo '<p>Crea carátulas JPG de 640 × 360 usando el icono oficial de cada PKG y sus colores. Actualiza únicamente la portada de la ficha; conserva las descripciones, versiones, enlaces, redes y estadísticas. Lee solo fragmentos del paquete HTTPS, nunca ejecuta los PKG. Si el servidor no ofrece el icono, puedes subirlo manualmente.</p>';
    if(!psxp_covers_gd_ready()){echo '<p class="notice notice-warning">Se necesita PHP GD con FreeType. Actívalo en tu alojamiento para generar carátulas.</p>';return;}
    if(!$rows){echo '<p>No hay fichas para procesar.</p>';return;}
    echo '<div id="psxp-covers" data-nonce="'.esc_attr($nonce).'" data-endpoint="'.esc_url(admin_url('admin-ajax.php')).'">';
    echo '<p><label><input id="psxp-cover-authorized" type="checkbox"> Tengo permiso para utilizar los iconos de las aplicaciones en mi catálogo.</label></p>';
    echo '<p><button id="psxp-cover-start" class="button button-primary" type="button">Generar carátulas pendientes ('.count(array_filter($rows,function($r){return !$r['ready'];})).')</button> <button id="psxp-cover-stop" class="button" type="button" disabled>Detener después de la actual</button> <button id="psxp-cover-restore" class="button" type="button">Restaurar portadas anteriores</button></p>';
    echo '<p><a class="button" href="'.esc_url(wp_nonce_url(admin_url('admin-post.php?action=psxp_download_covers'),'psxp_download_covers')).'">Descargar carátulas generadas (ZIP)</a></p>';
    echo '<p><progress id="psxp-cover-progress" max="'.count($rows).'" value="0" style="width: 350px; max-width: 100%"></progress> <span id="psxp-cover-summary" aria-live="polite"></span></p>';
    echo '<details><summary>Ver estado y previsualizar carátulas</summary><table class="widefat striped"><thead><tr><th>Aplicación</th><th>Carátula</th><th>Estado</th></tr></thead><tbody>';
    foreach($rows as $row){
        echo '<tr data-cover-id="'.esc_attr($row['id']).'" data-ready="'.($row['ready']?'1':'0').'"><td>'.esc_html($row['name']).'</td><td class="psxp-cover-preview">';
        if($row['ready'])echo '<a href="'.esc_url($row['cover']).'" target="_blank" rel="noopener"><img src="'.esc_url($row['cover']).'" width="128" height="72" loading="lazy" alt="'.esc_attr($row['name']).'"></a>';
        echo '</td><td class="psxp-cover-status">'.($row['ready']?'Generada':'Pendiente').'</td></tr>';
    }
    echo '</tbody></table></details><p><strong>Icono original manual:</strong> selecciona una ficha y sube su icono0.png si la lectura del PKG falla.</p><p><select id="psxp-manual-app">';
    foreach($rows as $row)echo '<option value="'.esc_attr($row['id']).'">'.esc_html($row['name']).'</option>';
    echo '</select> <input type="file" id="psxp-manual-icon" accept="image/png,.png"> <button id="psxp-manual-start" type="button" class="button">Crear portada con este icono</button></p></div>';
    wp_enqueue_script('psxp-covers',plugins_url('assets/covers.js',__FILE__),array(),'1.4.0',true);
}
