<?php
/**
 * Plugin Name: PSXPloits Store Catalog
 * Description: Gestiona el catálogo y las redes de la aplicación homebrew PSXPloits Store.
 * Version: 1.4.0
 * License: GPL-2.0-or-later
 */
if (!defined('ABSPATH')) exit;
const PSXP_OPTION = 'psxp_store_catalog_v1';
require_once __DIR__.'/covers.php';
function psxp_store_get() {
    $defaults=array('items'=>array(),'youtube'=>'','telegram'=>'','website'=>'https://www.psxploits.com');
    $data=get_option(PSXP_OPTION,$defaults);
    $data=is_array($data)?array_merge($defaults,$data):$defaults;
    if(empty($data['website']))$data['website']=$defaults['website'];
    return $data;
}
function psxp_store_https($value,$limit=2048) {
    $value=trim((string)$value);
    if ($value==='' || strlen($value)>$limit || strpos($value,'https://')!==0 ||
        preg_match('/[^\x21-\x7e]/',$value) || strpos($value,'\\')!==false || strpos($value,'#')!==false ||
        preg_match('/%(?![0-9a-f]{2})/i',$value)) return false;
    $parts=wp_parse_url($value);
    if (!$parts || empty($parts['host']) || isset($parts['user']) || isset($parts['pass']) || !filter_var($value,FILTER_VALIDATE_URL)) return false;
    if (isset($parts['port'])&&($parts['port']<1||$parts['port']>65535)) return false;
    return $value;
}
function psxp_store_text($value,$limit) {
    $value=sanitize_text_field((string)$value);
    if(strlen($value)>$limit) return false;
    return $value;
}
function psxp_store_rest() {
    $data=psxp_store_get(); $map=array();
    foreach($data['items'] as $item) {
        $url=$item['pkg_url']; unset($item['pkg_url']);$map[$url]=$item;
    }
    $response=rest_ensure_response(array('DATA'=>(object)$map,'SOCIALS'=>(object)array('youtube'=>$data['youtube'],'telegram'=>$data['telegram'],'website'=>$data['website'])));
    $response->header('Cache-Control','public, max-age=60');
    return $response;
}
// Anonymous completion events. No account, console ID, serial, or persistent device ID.
function psxp_stats_tables(){
    global $wpdb;
    return array($wpdb->prefix.'psxp_store_counts',$wpdb->prefix.'psxp_store_events');
}
function psxp_stats_migrate(){
    global $wpdb;
    if(get_option('psxp_stats_schema')==='1')return true;
    list($counts,$events)=psxp_stats_tables();
    require_once ABSPATH.'wp-admin/includes/upgrade.php';
    $charset=$wpdb->get_charset_collate();
    dbDelta("CREATE TABLE $counts (
        title_id char(9) NOT NULL,
        version varchar(16) NOT NULL,
        downloads bigint unsigned NOT NULL DEFAULT 0,
        installs bigint unsigned NOT NULL DEFAULT 0,
        PRIMARY KEY  (title_id,version)
    ) ENGINE=InnoDB $charset;");
    dbDelta("CREATE TABLE $events (
        event_id char(32) NOT NULL,
        created_at datetime NOT NULL,
        PRIMARY KEY  (event_id),
        KEY created_at (created_at)
    ) ENGINE=InnoDB $charset;");
    // Fail closed rather than reporting counts from a partially created schema.
    $ok=($wpdb->get_var($wpdb->prepare("SHOW TABLES LIKE %s",$wpdb->esc_like($counts)))===$counts&&
        $wpdb->get_var($wpdb->prepare("SHOW TABLES LIKE %s",$wpdb->esc_like($events)))===$events);
    if($ok)update_option('psxp_stats_schema','1',false);
    return $ok;
}
function psxp_stats_activate(){
    psxp_stats_migrate();
    if(!wp_next_scheduled('psxp_stats_cleanup'))wp_schedule_event(time()+3600,'daily','psxp_stats_cleanup');
}
register_activation_hook(__FILE__,'psxp_stats_activate');
register_deactivation_hook(__FILE__,function(){wp_clear_scheduled_hook('psxp_stats_cleanup');});
add_action('admin_init',function(){if(current_user_can('manage_options'))psxp_stats_activate();});
add_action('psxp_stats_cleanup',function(){
    global $wpdb;
    list($counts,$events)=psxp_stats_tables();
    $wpdb->query("DELETE FROM $events WHERE created_at < UTC_TIMESTAMP() - INTERVAL 30 DAY");
});
function psxp_stats_rest(){
    global $wpdb;
    if(!psxp_stats_migrate())return new WP_Error('psxp_stats_unavailable','Estadísticas no disponibles',array('status'=>503));
    list($counts,$events)=psxp_stats_tables();
    $rows=$wpdb->get_results("SELECT title_id,SUM(downloads) AS downloads FROM $counts GROUP BY title_id ORDER BY downloads DESC LIMIT 4096",ARRAY_A);
    if(!is_array($rows))return new WP_Error('psxp_stats_db','Estadísticas no disponibles',array('status'=>503));
    $allowed=array();foreach(psxp_store_get()['items'] as $item)$allowed[$item['title_id']]=true;
    $map=array();foreach($rows as $row)if(isset($allowed[$row['title_id']]))$map[$row['title_id']]=(string)$row['downloads'];
    $response=rest_ensure_response(array('DOWNLOADS'=>(object)$map));$response->header('Cache-Control','public, max-age=60');return $response;
}
function psxp_stats_event($request){
    global $wpdb;
    if(strlen($request->get_body())>512)return new WP_Error('psxp_event_size','Solicitud demasiado grande',array('status'=>400));
    $v=$request->get_json_params();
    if(!is_array($v)||count($v)!==5)return new WP_Error('psxp_event_invalid','Evento inválido',array('status'=>400));
    foreach(array('id','type','title_id','version','sha256') as $key)if(!isset($v[$key])||!is_string($v[$key]))
        return new WP_Error('psxp_event_invalid','Evento inválido',array('status'=>400));
    if(!preg_match('/^[a-f0-9]{32}$/D',$v['id'])||!in_array($v['type'],array('download','install'),true)||
       !preg_match('/^[A-Z]{4}[0-9]{5}$/D',$v['title_id'])||
       !preg_match('/^(?!\.$)(?!.*\.\.)[A-Za-z0-9._-]{1,16}$/D',$v['version'])||
       !preg_match('/^[a-f0-9]{64}$/D',$v['sha256']))
        return new WP_Error('psxp_event_invalid','Evento inválido',array('status'=>400));
    $found=false;foreach(psxp_store_get()['items'] as $item)if($item['title_id']===$v['title_id']&&$item['version']===$v['version']&&hash_equals($item['sha256'],$v['sha256'])){$found=true;break;}
    if(!$found)return new WP_Error('psxp_event_missing','Versión ya no publicada',array('status'=>410));
    // Best-effort abuse limit; no raw IP is stored by this plugin. Trust only
    // REMOTE_ADDR, not caller-provided forwarded headers. The key expires hourly.
    $remote=isset($_SERVER['REMOTE_ADDR'])?(string)$_SERVER['REMOTE_ADDR']:'';
    $key='psxp_evt_'.substr(hash_hmac('sha256',$remote.'|'.gmdate('YmdH'),wp_salt('nonce')),0,32);
    $hits=(int)get_transient($key);
    if($hits>=120)return new WP_Error('psxp_event_rate','Demasiadas solicitudes',array('status'=>429));
    set_transient($key,$hits+1,HOUR_IN_SECONDS);
    if(!psxp_stats_migrate())return new WP_Error('psxp_stats_db','Base de datos no disponible',array('status'=>503));
    list($counts,$events)=psxp_stats_tables();
    if($wpdb->query('START TRANSACTION')===false)return new WP_Error('psxp_stats_db','Base de datos no disponible',array('status'=>503));
    $insert=$wpdb->query($wpdb->prepare("INSERT IGNORE INTO $events (event_id,created_at) VALUES (%s,UTC_TIMESTAMP())",$v['id']));
    if($insert===false){$wpdb->query('ROLLBACK');return new WP_Error('psxp_stats_db','Error de estadísticas',array('status'=>503));}
    if($insert===1){
        $download=$v['type']==='download'?1:0;$install=$v['type']==='install'?1:0;
        $update=$wpdb->query($wpdb->prepare("INSERT INTO $counts (title_id,version,downloads,installs) VALUES (%s,%s,%d,%d) ON DUPLICATE KEY UPDATE downloads=downloads+%d,installs=installs+%d",
            $v['title_id'],$v['version'],$download,$install,$download,$install));
        if($update===false){$wpdb->query('ROLLBACK');return new WP_Error('psxp_stats_db','Error de estadísticas',array('status'=>503));}
    }
    if($wpdb->query('COMMIT')===false){$wpdb->query('ROLLBACK');return new WP_Error('psxp_stats_db','Error de estadísticas',array('status'=>503));}
    $response=rest_ensure_response(array('ok'=>true));$response->header('Cache-Control','no-store');return $response;
}
add_action('rest_api_init',function(){
    register_rest_route('psxploits-store/v1','/catalog',array('methods'=>'GET','callback'=>'psxp_store_rest','permission_callback'=>'__return_true'));
    register_rest_route('psxploits-store/v1','/stats',array('methods'=>'GET','callback'=>'psxp_stats_rest','permission_callback'=>'__return_true'));
    register_rest_route('psxploits-store/v1','/events',array('methods'=>'POST','callback'=>'psxp_stats_event','permission_callback'=>'__return_true'));
});
add_action('admin_menu',function(){add_menu_page('PSXPloits Store','PSXPloits Store','manage_options','psxp-store','psxp_store_admin','dashicons-store',58);});
function psxp_store_post($key) {return isset($_POST[$key])&&is_string($_POST[$key])?wp_unslash($_POST[$key]):'';}
function psxp_store_save() {
    if(!current_user_can('manage_options')) wp_die('Permiso insuficiente','',array('response'=>403));
    check_admin_referer('psxp_store_write');
    $data=psxp_store_get();$mode=psxp_store_post('mode');$error='';
    if($mode==='social'){
        foreach(array('youtube','telegram','website') as $key){
            $raw=trim(psxp_store_post($key));$url=$raw===''?($key==='website'?'https://www.psxploits.com':''):psxp_store_https($raw,200);
            if($url===false){$error='URL HTTPS no válida.';break;}
            $data[$key]=$url;
        }
    }elseif($mode==='self'){
        // Same DATA contract as ordinary apps, so older clients and plugins remain compatible.
        $id='psxp-self-release';
        $url=psxp_store_https(psxp_store_post('self_url'));
        $version=trim(psxp_store_post('self_version'));
        $size=trim(psxp_store_post('self_size'));
        $sha=strtolower(trim(psxp_store_post('self_sha256')));
        if(!$url||!preg_match('/^[0-9]{2}\.[0-9]{2}$/D',$version)||
            !preg_match('/^[1-9][0-9]{0,19}$/D',$size)||
            (strlen($size)===20&&strcmp($size,'18446744073709551615')>0)||
            !preg_match('/^[a-f0-9]{64}$/D',$sha)||psxp_store_post('authorized')!=='yes')
            $error='Revisa versión XX.YY, URL HTTPS, tamaño, SHA-256 y autorización.';
        if(!isset($data['items'][$id])&&count($data['items'])>=4096)$error='Límite de aplicaciones alcanzado.';
        foreach($data['items'] as $other_id=>$other)
            if($other_id!==$id&&($other['pkg_url']===$url||($other['title_id']==='PSXP00001'&&$other['version']===$version)))
                $error='Ya existe una entrada con esa URL o versión de la Store.';
        if(!$error)$data['items'][$id]=array('pkg_url'=>$url,'title_id'=>'PSXP00001','name'=>'PSXPloits Store','developer'=>'PSXPloits',
            'version'=>$version,'size'=>$size,'sha256'=>$sha,'category'=>'utilities','featured'=>'no','cover_url'=>null,
            'description_es'=>'Nueva versión de PSXPloits Store. La instalación requiere cerrar la aplicación.',
            'description_en'=>'New PSXPloits Store release. Installation requires closing the app.',
            'description_pt'=>'Nova versão da PSXPloits Store. A instalação requer fechar o aplicativo.');
    }elseif($mode==='delete'){
        $id=psxp_store_post('id'); if(isset($data['items'][$id])) unset($data['items'][$id]);else $error='Aplicación no encontrada.';
    }elseif($mode==='app'){
        $id=psxp_store_post('id');if($id!==''&&!isset($data['items'][$id]))$error='Aplicación no encontrada.';
        if($id===''&&count($data['items'])>=4096)$error='Límite de aplicaciones alcanzado.';
        $item=array();
        $item['pkg_url']=psxp_store_https(psxp_store_post('pkg_url'));
        $item['title_id']=strtoupper(trim(psxp_store_post('title_id')));
        $item['version']=trim(psxp_store_post('version'));
        $item['size']=trim(psxp_store_post('size'));
        $item['sha256']=strtolower(trim(psxp_store_post('sha256')));
        $item['category']=psxp_store_post('category');$item['featured']=psxp_store_post('featured')==='yes'?'yes':'no';
        $cover=trim(psxp_store_post('cover_url'));$item['cover_url']=$cover===''?null:psxp_store_https($cover);
        if(!$item['pkg_url']||$item['cover_url']===false||!preg_match('/^[A-Z]{4}[0-9]{5}$/D',$item['title_id'])||
            !preg_match('/^(?!\.$)(?!.*\.\.)[A-Za-z0-9._-]{1,16}$/D',$item['version'])||
            !preg_match('/^[1-9][0-9]{0,19}$/D',$item['size'])||
            (strlen($item['size'])===20&&strcmp($item['size'],'18446744073709551615')>0)||
            !preg_match('/^[a-f0-9]{64}$/D',$item['sha256'])||
            !in_array($item['category'],array('utilities','emulators','multimedia','ports','network','pkg_stores'),true))$error='Revisa URL, Title ID, versión, tamaño, SHA-256 y categoría.';
        foreach(array('name'=>96,'developer'=>96,'description_en'=>640,'description_es'=>640,'description_pt'=>640,'min_fw'=>16,'release'=>32) as $key=>$limit){
            $text=psxp_store_text(psxp_store_post($key),$limit);
            if($text===false || ($key==='name'&&$text===''))$error='Texto demasiado largo o nombre vacío.';
            $item[$key]=$text===''?null:$text;
        }
        foreach($data['items'] as $other_id=>$other)if($other_id!==$id&&
          ($other['pkg_url']===$item['pkg_url']||($other['title_id']===$item['title_id']&&$other['version']===$item['version'])))$error='URL o Title ID/versión duplicados.';
        if(psxp_store_post('authorized')!=='yes')$error='Confirma que tienes permiso para distribuir este paquete.';
        if(!$error){if(!$id)$id=wp_generate_uuid4();$data['items'][$id]=$item;}
    }else $error='Operación no válida.';
    if(!$error){
        $json=wp_json_encode($data);
        if(!$json||strlen($json)>1900000)$error='El catálogo supera el tamaño permitido.';
        else update_option(PSXP_OPTION,$data,false);
    }
    // Admin-only, per-user notices, never expose input as markup.
    set_transient('psxp_notice_'.get_current_user_id(),$error?:'Guardado correctamente.',60);
    wp_safe_redirect(admin_url('admin.php?page=psxp-store'));exit;
}
add_action('admin_post_psxp_store_write','psxp_store_save');
function psxp_store_field($key,$label,$item,$required=false) {
    $value=isset($item[$key])?$item[$key]:'';
    echo '<tr><th scope="row"><label for="'.esc_attr($key).'">'.esc_html($label).'</label></th><td>';
    if(strpos($key,'description_')===0)echo '<textarea id="'.esc_attr($key).'" name="'.esc_attr($key).'" rows="3" class="large-text">'.esc_textarea($value).'</textarea>';
    else echo '<input id="'.esc_attr($key).'" name="'.esc_attr($key).'" class="regular-text" value="'.esc_attr($value).'" '.($required?'required':'').'>';
    echo '</td></tr>';
}
function psxp_store_begin($mode) {
    echo '<form method="post" action="'.esc_url(admin_url('admin-post.php')).'"><input type="hidden" name="action" value="psxp_store_write"><input type="hidden" name="mode" value="'.esc_attr($mode).'">';
    wp_nonce_field('psxp_store_write');
}
function psxp_stats_admin($data){
    global $wpdb;
    echo '<hr><h2>Estadísticas de PSXPloits Store</h2><p>Descargas verificadas e instalaciones confirmadas comunicadas por la Store 01.02 o superior. Son cifras aproximadas: el cliente puede desactivar los eventos anónimos o no tener conexión; no representan usuarios únicos.</p>';
    if(!psxp_stats_migrate()){echo '<p>No se pudo crear la base de datos de estadísticas.</p>';return;}
    list($counts,$events)=psxp_stats_tables();
    $totals=$wpdb->get_row("SELECT COALESCE(SUM(downloads),0) AS downloads,COALESCE(SUM(installs),0) AS installs FROM $counts",ARRAY_A);
    if(!is_array($totals)){echo '<p>Estadísticas no disponibles.</p>';return;}
    echo '<p><strong>Descargas: '.esc_html($totals['downloads']).' · Instalaciones: '.esc_html($totals['installs']).'</strong></p>';
    $names=array();foreach($data['items'] as $item)$names[$item['title_id']]=$item['name'];
    $rows=$wpdb->get_results("SELECT title_id,SUM(downloads) AS downloads,SUM(installs) AS installs FROM $counts GROUP BY title_id ORDER BY downloads DESC LIMIT 100",ARRAY_A);
    echo '<table class="widefat striped"><thead><tr><th>Aplicación</th><th>Title ID</th><th>Descargas</th><th>Instalaciones</th></tr></thead><tbody>';
    foreach((array)$rows as $row)echo '<tr><td>'.esc_html(isset($names[$row['title_id']])?$names[$row['title_id']]:'—').'</td><td>'.esc_html($row['title_id']).'</td><td>'.esc_html($row['downloads']).'</td><td>'.esc_html($row['installs']).'</td></tr>';
    if(!$rows)echo '<tr><td colspan="4">Todavía no hay eventos registrados.</td></tr>';
    echo '</tbody></table><p>Los identificadores aleatorios de evento se conservan 30 días para evitar duplicados. Los totales son acumulados; el límite temporal por IP se guarda como hash efímero. El plugin no recoge nombres, correos ni identificadores permanentes de consola.</p>';
}
// Import and export only catalog entries. The REST contract, statistics,
// social configuration and Store self-update entry remain unchanged.
function psxp_import_validate_item($row){
    if(!is_array($row))return 'La ficha no es un objeto.';
    foreach(array('pkg_url','title_id','version','size','sha256','name','category') as $key){
        if(!isset($row[$key])||(!is_string($row[$key])&& !($key==='size'&&is_int($row[$key]))))
            return 'Falta un campo obligatorio o tiene un tipo incorrecto: '.$key.'.';
    }
    $item=array();
    $item['pkg_url']=psxp_store_https($row['pkg_url']);
    $item['title_id']=strtoupper(trim($row['title_id']));
    $item['version']=trim($row['version']);
    $item['size']=trim((string)$row['size']);
    $item['sha256']=strtolower(trim($row['sha256']));
    $item['category']=$row['category'];
    if(isset($row['featured'])&&!in_array($row['featured'],array('yes','no'),true))return 'Destacada debe ser yes o no.';
    $item['featured']=isset($row['featured'])?$row['featured']:'no';
    if(isset($row['cover_url'])&&!is_string($row['cover_url']))return 'La portada no es una URL de texto.';
    $cover=isset($row['cover_url'])?trim($row['cover_url']):'';
    $item['cover_url']=$cover===''?null:psxp_store_https($cover);
    if(!$item['pkg_url']||$item['cover_url']===false||
        !preg_match('/^[A-Z]{4}[0-9]{5}$/D',$item['title_id'])||
        !preg_match('/^(?!\.$)(?!.*\.\.)[A-Za-z0-9._-]{1,16}$/D',$item['version'])||
        !preg_match('/^[1-9][0-9]{0,19}$/D',$item['size'])||
        (strlen($item['size'])===20&&strcmp($item['size'],'18446744073709551615')>0)||
        !preg_match('/^[a-f0-9]{64}$/D',$item['sha256'])||
        !in_array($item['category'],array('utilities','emulators','multimedia','ports','network','pkg_stores'),true))
        return 'URL, Title ID, versión, tamaño, SHA-256 o categoría incorrectos.';
    foreach(array('name'=>96,'developer'=>96,'description_en'=>640,'description_es'=>640,'description_pt'=>640,'min_fw'=>16,'release'=>32) as $key=>$limit){
        if(isset($row[$key])&&!is_string($row[$key]))return 'Campo de texto inválido: '.$key.'.';
        $str=psxp_store_text(isset($row[$key])?$row[$key]:'',$limit);
        if($str===false||($key==='name'&&$str===''))return 'Texto demasiado largo o nombre vacío: '.$key.'.';
        $item[$key]=$str===''?null:$str;
    }
    return $item;
}
function psxp_import_decode($json){
    if(!is_string($json)||strlen($json)>1900000)return new WP_Error('psxp_import_size','El archivo supera el límite de 1,9 MB.');
    if(substr($json,0,3)==="\xef\xbb\xbf")$json=substr($json,3);
    $doc=json_decode($json,true,32,JSON_BIGINT_AS_STRING);
    if(json_last_error()!==JSON_ERROR_NONE||!is_array($doc))return new WP_Error('psxp_import_json','JSON inválido.');
    if(isset($doc['DATA'])&&is_array($doc['DATA'])){
        $rows=array();
        foreach($doc['DATA'] as $url=>$row){
            if(is_array($row))$row['pkg_url']=(string)$url;
            $rows[]=$row;
        }
    }elseif(isset($doc['schema'],$doc['items'])&&$doc['schema']==='psxploits-store-import-v1'&&is_array($doc['items'])){
        $rows=$doc['items'];
    }else return new WP_Error('psxp_import_format','Formato no reconocido. Utiliza el JSON de importación PSXPloits Store o un catálogo DATA.');
    if(count($rows)>4096)return new WP_Error('psxp_import_count','El archivo supera el límite de 4096 fichas.');
    return $rows;
}
function psxp_import_plan($rows,$data){
    $titles=array();$urls=array();$new=array();$report=array();$skipped=0;$invalid=0;
    foreach($data['items'] as $existing){
        if(isset($existing['title_id']))$titles[$existing['title_id']]=true;
        if(isset($existing['pkg_url']))$urls[$existing['pkg_url']]=true;
    }
    $i=0;
    foreach($rows as $row){
        ++$i;
        $item=psxp_import_validate_item($row);
        $label='Ficha '.$i;
        if(is_array($row)&&isset($row['name'])&&is_string($row['name']))$label.=' — '.substr(sanitize_text_field($row['name']),0,96);
        if(is_string($item)){++$invalid;$report[]=array($label,'Inválida',$item);continue;}
        if($item['title_id']==='PSXP00001'){++$skipped;$report[]=array($label,'Omitida','La actualización de la Store se gestiona por separado.');continue;}
        if(isset($titles[$item['title_id']])||isset($urls[$item['pkg_url']])){++$skipped;$report[]=array($label,'Omitida','Ya existe ese Title ID o esa URL. No se sobrescribe.');continue;}
        if(count($data['items'])+count($new)>=4096){++$invalid;$report[]=array($label,'Inválida','Límite del catálogo alcanzado.');continue;}
        $titles[$item['title_id']]=true;$urls[$item['pkg_url']]=true;$new[]=$item;
        $report[]=array($label,'Nueva','Lista para añadir.');
    }
    return array('new'=>$new,'skipped'=>$skipped,'invalid'=>$invalid,'report'=>$report);
}
function psxp_import_admin_post(){
    if(!current_user_can('manage_options'))wp_die('Permiso insuficiente','',array('response'=>403));
    check_admin_referer('psxp_store_import');
    $mode=psxp_store_post('import_mode');
    $file=isset($_FILES['catalog_json'])?$_FILES['catalog_json']:null;
    $notice='';$result=null;
    $is_commit=$mode==='apply';
    if(!in_array($mode,array('preview','apply'),true))$notice='Operación no válida.';
    elseif($is_commit&&psxp_store_post('authorized')!=='yes')$notice='Confirma que tienes permiso para distribuir todos los PKG y sus portadas.';
    elseif(!is_array($file)||!isset($file['error'],$file['tmp_name'],$file['size'])||$file['error']!==UPLOAD_ERR_OK||
        !is_string($file['tmp_name'])||!is_int($file['size'])||$file['size']<1||$file['size']>1900000||!is_uploaded_file($file['tmp_name']))$notice='Selecciona un JSON válido de hasta 1,9 MB.';
    else{
        $json=file_get_contents($file['tmp_name'],false,null,0,1900001);
        $rows=psxp_import_decode($json);
        if(is_wp_error($rows))$notice=$rows->get_error_message();
        else{
            $data=psxp_store_get();
            $result=psxp_import_plan($rows,$data);
            $count=count($result['new']);
            $notice=($is_commit?'Importación':'Vista previa').': '.$count.' nuevas, '.$result['skipped'].' omitidas, '.$result['invalid'].' inválidas.';
            if($is_commit&&$count){
                foreach($result['new'] as $new)$data['items'][wp_generate_uuid4()]=$new;
                $encoded=wp_json_encode($data);
                if(!$encoded||strlen($encoded)>1900000)$notice='No se ha importado nada: el catálogo resultante supera el tamaño permitido.';
                elseif(!update_option(PSXP_OPTION,$data,false))$notice='No se pudo guardar el catálogo. Comprueba el estado antes de reintentar.';
                else $notice='Importadas '.$count.' aplicaciones. Omitidas: '.$result['skipped'].'. Inválidas: '.$result['invalid'].'.';
            }
        }
    }
    // Only keep the bounded, plain-text report for the requesting admin.
    if($result){
        set_transient('psxp_import_report_'.get_current_user_id(),array(
            'rows'=>array_slice($result['report'],0,300),'total'=>count($result['report'])),300);
    }else delete_transient('psxp_import_report_'.get_current_user_id());
    set_transient('psxp_notice_'.get_current_user_id(),$notice,60);
    wp_safe_redirect(admin_url('admin.php?page=psxp-store'));exit;
}
add_action('admin_post_psxp_store_import','psxp_import_admin_post');
function psxp_import_export(){
    if(!current_user_can('manage_options'))wp_die('Permiso insuficiente','',array('response'=>403));
    check_admin_referer('psxp_store_export');
    $rows=array();
    foreach(psxp_store_get()['items'] as $item)if(isset($item['title_id'])&&$item['title_id']!=='PSXP00001')$rows[]=$item;
    $json=wp_json_encode(array('schema'=>'psxploits-store-import-v1','items'=>$rows),JSON_PRETTY_PRINT|JSON_UNESCAPED_UNICODE|JSON_UNESCAPED_SLASHES);
    if(!$json)wp_die('No se pudo exportar el catálogo.');
    nocache_headers();
    header('Content-Type: application/json; charset=utf-8');
    header('Content-Disposition: attachment; filename="psxploits-catalogo-'.gmdate('Y-m-d').'.json"');
    echo $json;exit;
}
add_action('admin_post_psxp_store_export','psxp_import_export');
function psxp_import_admin(){
    echo '<hr><h2>Importar / exportar aplicaciones</h2>';
    echo '<p>Sube un catálogo JSON. Se añadirán únicamente las aplicaciones nuevas; nunca se sobrescriben fichas existentes, redes sociales, estadísticas ni actualizaciones de la Store. Las fichas inválidas se omiten. Las URL y el SHA-256 se validan en formato; no se descargan ni se ejecutan los PKG desde WordPress.</p>';
    echo '<form method="post" enctype="multipart/form-data" action="'.esc_url(admin_url('admin-post.php')).'">';
    echo '<input type="hidden" name="action" value="psxp_store_import">';
    wp_nonce_field('psxp_store_import');
    echo '<p><label for="psxp-catalog-json"><strong>Archivo JSON</strong></label> <input type="file" id="psxp-catalog-json" name="catalog_json" accept=".json,application/json" required></p>';
    echo '<p><label><input type="checkbox" name="authorized" value="yes"> Tengo permiso para distribuir los paquetes y sus portadas.</label></p>';
    echo '<p><button class="button" type="submit" name="import_mode" value="preview">Previsualizar sin guardar</button> <button class="button button-primary" type="submit" name="import_mode" value="apply">Importar aplicaciones nuevas</button></p></form>';
    echo '<p>Si haces una vista previa, vuelve a seleccionar el archivo antes de importarlo.</p>';
    $export=wp_nonce_url(admin_url('admin-post.php?action=psxp_store_export'),'psxp_store_export');
    echo '<p><a class="button" href="'.esc_url($export).'">Exportar catálogo JSON</a></p>';
    $report=get_transient('psxp_import_report_'.get_current_user_id());delete_transient('psxp_import_report_'.get_current_user_id());
    if(is_array($report)&&isset($report['rows'])){
        echo '<h3>Resultado de la revisión</h3><table class="widefat striped"><thead><tr><th>Ficha</th><th>Estado</th><th>Detalle</th></tr></thead><tbody>';
        foreach($report['rows'] as $row)echo '<tr><td>'.esc_html($row[0]).'</td><td>'.esc_html($row[1]).'</td><td>'.esc_html($row[2]).'</td></tr>';
        echo '</tbody></table>';
        if($report['total']>count($report['rows']))echo '<p>Se muestran las primeras 300 fichas del informe.</p>';
    }
}

function psxp_store_admin(){
    if(!current_user_can('manage_options')) return;
    $data=psxp_store_get();$notice=get_transient('psxp_notice_'.get_current_user_id());delete_transient('psxp_notice_'.get_current_user_id());
    $edit=isset($_GET['edit'])&&is_string($_GET['edit'])?sanitize_text_field(wp_unslash($_GET['edit'])):'';
    $item=isset($data['items'][$edit])?$data['items'][$edit]:array();if(!$item)$edit='';
    $cats=array('utilities'=>'Herramientas','emulators'=>'Emuladores','multimedia'=>'Multimedia','ports'=>'Ports','network'=>'Internet y red','pkg_stores'=>'Tiendas de PKGs');
    echo '<div class="wrap"><h1>PSXPloits Store</h1>';
    if($notice)echo '<div class="notice notice-info"><p>'.esc_html($notice).'</p></div>';
    echo '<p>Endpoint público para la aplicación: <code>'.esc_html(rest_url('psxploits-store/v1/catalog')).'</code></p>';
    echo '<h2>Redes sociales y web oficial</h2>';psxp_store_begin('social');echo '<table class="form-table">';psxp_store_field('youtube','URL de YouTube',$data);psxp_store_field('telegram','URL de Telegram',$data);psxp_store_field('website','URL de la web oficial',$data);echo '</table>';submit_button('Guardar enlaces');echo '</form>';
    $release=isset($data['items']['psxp-self-release'])?$data['items']['psxp-self-release']:array();
    $fields=array('self_version'=>isset($release['version'])?$release['version']:'',
        'self_url'=>isset($release['pkg_url'])?$release['pkg_url']:'',
        'self_size'=>isset($release['size'])?$release['size']:'',
        'self_sha256'=>isset($release['sha256'])?$release['sha256']:'');
    echo '<hr><h2>Actualizaciones de PSXPloits Store</h2><p>Publica un PKG propio con Title ID PSXP00001 y una versión superior a la instalada. La consola detectará la actualización al abrir la Store. Introduce los datos exactos del archivo ya compilado.</p>';
    psxp_store_begin('self');echo '<table class="form-table">';
    psxp_store_field('self_version','Versión XX.YY',$fields,true);
    psxp_store_field('self_url','URL directa HTTPS del PKG',$fields,true);
    psxp_store_field('self_size','Tamaño exacto en bytes',$fields,true);
    psxp_store_field('self_sha256','SHA-256',$fields,true);
    echo '<tr><th>Confirmación</th><td><label><input type="checkbox" name="authorized" value="yes" required> Es mi PKG oficial de PSXPloits Store, listo y probado.</label></td></tr></table>';
    submit_button('Publicar actualización');echo '</form>';
    psxp_import_admin();
    psxp_covers_admin($data);
    psxp_stats_admin($data);
    echo '<hr><h2>Aplicaciones ('.count($data['items']).')</h2><table class="widefat striped"><thead><tr><th>Nombre</th><th>Categoría</th><th>Versión</th><th>Acciones</th></tr></thead><tbody>';
    foreach($data['items'] as $id=>$a){
        echo '<tr><td>'.esc_html($a['name']).'</td><td>'.esc_html(isset($cats[$a['category']])?$cats[$a['category']]:$a['category']).'</td><td>'.esc_html($a['version']).'</td><td><a href="'.esc_url(add_query_arg(array('page'=>'psxp-store','edit'=>$id),admin_url('admin.php'))).'">Editar</a> ';
        psxp_store_begin('delete');echo '<input type="hidden" name="id" value="'.esc_attr($id).'"><button type="submit" class="button button-small">Eliminar</button></form></td></tr>';
    }
    echo '</tbody></table><h2>'.($edit?'Editar aplicación':'Añadir aplicación').'</h2>';
    if($edit)echo '<p><a href="'.esc_url(admin_url('admin.php?page=psxp-store')).'">Crear nueva</a></p>';
    psxp_store_begin('app');echo '<input type="hidden" name="id" value="'.esc_attr($edit).'"><table class="form-table">';
    foreach(array('name'=>'Nombre','title_id'=>'Title ID (ej. ABCD00001)','version'=>'Versión','developer'=>'Desarrollador','pkg_url'=>'URL HTTPS directa del PKG','size'=>'Tamaño exacto en bytes','sha256'=>'SHA-256 (64 caracteres hex.)','cover_url'=>'URL HTTPS de portada PNG/JPG','min_fw'=>'Firmware mínimo (opcional)','release'=>'Fecha de publicación (opcional)','description_es'=>'Descripción en español','description_en'=>'Descripción en inglés','description_pt'=>'Descrição em português (Brasil)') as $key=>$label)psxp_store_field($key,$label,$item,in_array($key,array('name','title_id','version','pkg_url','size','sha256'),true));
    echo '<tr><th>Categoría</th><td><select name="category">';foreach($cats as $id=>$label)echo '<option value="'.esc_attr($id).'" '.selected(isset($item['category'])?$item['category']:'utilities',$id,false).'>'.esc_html($label).'</option>';echo '</select></td></tr>';
    echo '<tr><th>Destacada</th><td><label><input type="checkbox" name="featured" value="yes" '.checked(isset($item['featured'])?$item['featured']:'no','yes',false).'> Mostrar primero</label></td></tr>';
    echo '<tr><th>Autorización</th><td><label><input type="checkbox" name="authorized" value="yes" required> Tengo permiso para distribuir este paquete y su portada.</label></td></tr></table>';submit_button('Guardar aplicación');echo '</form></div>';
}
